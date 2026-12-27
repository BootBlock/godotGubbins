#pragma once

#include <atomic>
#include <cstdint>
#include <thread>
#include <utility>

namespace gubbins::logic {

/// When the next read is due: at most one in flight, and one an interval on a schedule kept to the asks, measured from
/// when each read was asked for (never from when it finished, which comes later by the read's own time). An ask up to
/// an eighth of an interval either side of the schedule keeps it, so an asker that samples once an interval (a board
/// at the reading's rate), whose frames land a little either side, gets a read at each sample rather than at every
/// other, and its jitter never makes the schedule drift. An ask outside that (a pause, nothing asked for a while, or a
/// caller that asks before it is due) starts the schedule afresh from then. So reads come once an interval while asked
/// for, and never less than three quarters of one apart.
class ReadSchedule {
public:
	explicit constexpr ReadSchedule(std::int64_t interval_usec) :
			interval_usec_(interval_usec > 0 ? interval_usec : 0), slack_usec_(interval_usec_ / SLACK_PARTS) {}

	/// Whether a read should start at `now_usec`: none in flight, and none asked yet or the schedule's next read
	/// within the slack.
	bool due(std::int64_t now_usec) const {
		return !in_flight_ && (!asked_ || now_usec >= next_usec_ - slack_usec_);
	}

	/// A read was asked for at `now_usec`: one is in flight, and the next is due an interval after the schedule's
	/// (kept where the ask was within its slack) or after the ask.
	void started(std::int64_t now_usec) {
		const bool on_schedule = asked_ && now_usec >= next_usec_ - slack_usec_ && now_usec <= next_usec_ + slack_usec_;
		next_usec_ = (on_schedule ? next_usec_ : now_usec) + interval_usec_;
		asked_ = true;
		in_flight_ = true;
	}
	void finished() { in_flight_ = false; }
	bool in_flight() const { return in_flight_; }
	/// Forgets every ask: the next is due at once.
	void reset() {
		in_flight_ = false;
		asked_ = false;
		next_usec_ = 0;
	}

private:
	/// The slack either side of the schedule, as a part of the interval.
	static constexpr std::int64_t SLACK_PARTS = 8;

	std::int64_t interval_usec_;
	std::int64_t slack_usec_;
	/// When the next read is due on the schedule, once one was asked for.
	std::int64_t next_usec_ = 0;
	bool asked_ = false;
	bool in_flight_ = false;
};

/// A reading a worker thread of its own takes for one asking thread (the main thread), so a read that costs the
/// platform's time never costs the asker's: the one mechanism behind every slow reading of the machine (its memory,
/// its counters).
///
/// The asker owns the reading in force; the worker writes the next into a slot of its own and publishes it by a done
/// flag (release), which the asker claims (acquire), so neither ever waits on a lock. At most one read is in flight:
/// an ask while one is coalesces into it. A read is due once an interval on the schedule of the asks
/// (`ReadSchedule`). The worker is started by the first ask and parked between asks (an atomic wait, no timer); `stop`
/// joins it after any read in flight.
///
/// `Reading` is copyable; a claim copies the worker's slot over the reading in force, so a reading whose members keep
/// their room keeps it. `ReadFn` is called on the worker as `read(Reading &)`
/// and fills the slot, which keeps what the last read left in it (its buffers' room).
///
/// Everything but the read itself is the asker's: one thread asks, claims and stops. What the asker writes before an
/// ask is visible to the read it asks for (the ask is a sequentially consistent store the worker's wake reads), and
/// a caller that hands the read a request writes it only while no read is in flight (`in_flight`).
template <typename Reading, typename ReadFn>
class WorkerReading {
public:
	WorkerReading(std::int64_t interval_usec, ReadFn read) : schedule_(interval_usec), read_(std::move(read)) {}
	~WorkerReading() { stop(); }
	WorkerReading(const WorkerReading &) = delete;
	WorkerReading &operator=(const WorkerReading &) = delete;

	/// Takes the reading the worker finished as the one in force, if it has finished one; true when it took one. A
	/// reading is taken once.
	bool claim() {
		if (!schedule_.in_flight() || !done_.load(std::memory_order_acquire)) {
			return false;
		}
		in_force_ = from_worker_;
		done_.store(false, std::memory_order_relaxed);
		schedule_.finished();
		return true;
	}

	/// Whether a read is due at `now_usec`: none in flight, and the schedule's next read come (`ReadSchedule`).
	bool due(std::int64_t now_usec) const { return schedule_.due(now_usec); }

	/// Asks the worker for a read at `now_usec`, starting it at the first ask; false, and nothing asked, while one is
	/// in flight (the ask coalesces into it).
	bool ask(std::int64_t now_usec) {
		if (schedule_.in_flight()) {
			return false;
		}
		schedule_.started(now_usec);
		if (!worker_.joinable()) {
			stopping_.store(false, std::memory_order_relaxed);
			worker_ = std::thread(&WorkerReading::run, this);
		}
		asked_.store(true);
		asked_.notify_one();
		return true;
	}

	/// Claims a finished reading, then asks for the next where one is due at `now_usec`: the whole round of an asker
	/// that hands the read nothing. True when it claimed one.
	bool refresh(std::int64_t now_usec) {
		const bool claimed = claim();
		if (due(now_usec)) {
			ask(now_usec);
		}
		return claimed;
	}

	/// The reading in force; the asker may change it (forget a figure it no longer holds, say).
	const Reading &in_force() const { return in_force_; }
	Reading &in_force() { return in_force_; }
	/// Whether a read was asked for and not yet claimed.
	bool in_flight() const { return schedule_.in_flight(); }
	/// Whether the worker has been started (by the first ask) and not stopped.
	bool started() const { return worker_.joinable(); }
	/// The reads the worker has finished since it was made or last stopped: any thread.
	std::int64_t read_count() const { return reads_.load(std::memory_order_relaxed); }

	/// Blocks until the read in flight has finished (claimable), at once when none is: for a caller that may wait (a
	/// test), never the main thread of a frame.
	void wait_finished() const {
		if (schedule_.in_flight()) {
			done_.wait(false, std::memory_order_acquire);
		}
	}

	/// Stops the worker (after any read in flight) and forgets every reading, the count of reads and the schedule; a
	/// later ask starts it afresh.
	void stop() {
		if (worker_.joinable()) {
			stopping_.store(true);
			asked_.store(true);
			asked_.notify_one();
			worker_.join();
		}
		asked_.store(false, std::memory_order_relaxed);
		schedule_.reset();
		in_force_ = Reading{};
		from_worker_ = Reading{};
		done_.store(false, std::memory_order_relaxed);
		reads_.store(0, std::memory_order_relaxed);
	}

private:
	/// The worker: waits to be asked, reads, hands the reading over, until asked to stop.
	void run() {
		while (true) {
			asked_.wait(false);
			// Cleared before the stop is read: `stop` sets the stop before it asks, so an ask this clears is never a
			// stop this misses.
			asked_.store(false);
			if (stopping_.load()) {
				return;
			}
			read_(from_worker_);
			reads_.fetch_add(1, std::memory_order_relaxed);
			done_.store(true, std::memory_order_release);
			done_.notify_all();
		}
	}

	ReadSchedule schedule_;
	ReadFn read_;
	Reading in_force_{};
	std::thread worker_;
	// Set by the asker to ask for a read (or to stop), cleared by the worker as it starts one.
	std::atomic<bool> asked_{ false };
	std::atomic<bool> stopping_{ false };
	// What the worker writes, published by `done_` (release) and taken by the asker (acquire).
	Reading from_worker_{};
	std::atomic<bool> done_{ false };
	std::atomic<std::int64_t> reads_{ 0 };
};

} // namespace gubbins::logic
