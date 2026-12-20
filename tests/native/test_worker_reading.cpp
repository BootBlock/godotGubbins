// Pins WorkerReading, the one worker-thread reader behind the machine memory and the counters, with a fed clock and a
// fake read. The regressions each catches: a second read started while one is in flight, or one started well before
// the schedule's next; a schedule measured from when a read finished rather than from when it was asked for, or with
// no slack, so an asker that samples once an interval gets a read at every other sample; a schedule a late or early
// asker drifts, or one a pause makes burst; an ask during a read not coalesced into it (two reads); a reading claimed
// twice, or claimed before the worker finished it; the worker started before the first ask; a reading's room lost on
// the way over; and a stop that returns before the read in flight finished, reads again afterwards, or keeps the old
// reading or schedule.
#include <doctest/doctest.h>

#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <thread>
#include <vector>

#include "core/logic/worker_reading.h"

using gubbins::logic::ReadSchedule;
using gubbins::logic::WorkerReading;

namespace {

struct FakeReading {
	std::int64_t value = 0;
	std::int64_t taken_at_usec = -1;
	std::vector<int> buffer;
};

/// What the fake read is fed: the clock it stamps a reading with, and a gate that holds a read in flight until opened.
struct Feed {
	std::atomic<std::int64_t> clock{ 0 };
	std::atomic<bool> open{ true };
	std::atomic<bool> reading{ false };
	std::atomic<int> reads{ 0 };
};

struct FakeRead {
	Feed *feed;
	void operator()(FakeReading &reading) const {
		feed->reading.store(true);
		feed->reading.notify_all();
		feed->open.wait(false);
		reading.value = feed->reads.fetch_add(1) + 1;
		reading.taken_at_usec = feed->clock.load();
		reading.buffer.resize(16);
		feed->reading.store(false);
	}
};

using Reader = WorkerReading<FakeReading, FakeRead>;

constexpr std::int64_t INTERVAL = 1'000'000;

} // namespace

TEST_CASE("a read is due once an interval after the last was asked for, within an eighth, and never two at once") {
	ReadSchedule schedule(INTERVAL);
	CHECK(schedule.due(0)); // none asked yet
	schedule.started(600'000);
	CHECK_FALSE(schedule.due(5'000'000)); // one in flight
	schedule.finished();
	CHECK_FALSE(schedule.due(1'474'999));
	CHECK(schedule.due(1'475'000)); // an eighth early
	schedule.reset();
	CHECK(schedule.due(0));
}

TEST_CASE("an asker that samples once an interval, its frames either side of the schedule, gets a read each time") {
	ReadSchedule schedule(INTERVAL);
	// A board's samples: each lands a frame or so after its own schedule, so some come just under an interval after
	// the last.
	for (const std::int64_t now : { 16'000, 1'001'000, 1'998'000, 3'030'000, 3'995'000, 5'110'000, 6'016'000 }) {
		CHECK(schedule.due(now));
		schedule.started(now);
		schedule.finished();
	}
}

TEST_CASE("the schedule keeps to itself, and a pause or an early ask starts it afresh without a burst") {
	ReadSchedule schedule(INTERVAL);
	schedule.started(0);
	schedule.finished();
	schedule.started(1'120'000); // late within the slack: the schedule stays at 1 s a read
	schedule.finished();
	CHECK_FALSE(schedule.due(1'874'999));
	CHECK(schedule.due(1'875'000));
	schedule.started(4'500'000); // a pause: afresh from here, never a read to catch up
	schedule.finished();
	CHECK_FALSE(schedule.due(4'600'000));
	CHECK_FALSE(schedule.due(5'374'999));
	CHECK(schedule.due(5'375'000));
	schedule.started(5'000'000); // asked before it was due: afresh from the ask
	schedule.finished();
	CHECK_FALSE(schedule.due(5'874'999));
	CHECK(schedule.due(5'875'000));
}

TEST_CASE("nothing runs until the first ask, and a finished reading is claimed once") {
	Feed feed;
	Reader reader(INTERVAL, FakeRead{ &feed });
	CHECK_FALSE(reader.started());
	CHECK_FALSE(reader.claim()); // nothing asked
	CHECK(reader.due(0));
	CHECK(reader.ask(0));
	CHECK(reader.started());
	reader.wait_finished();
	CHECK(reader.read_count() == 1);
	CHECK(reader.claim());
	CHECK(reader.in_force().value == 1);
	CHECK(reader.in_force().buffer.size() == 16); // the reading's room came over with it
	CHECK_FALSE(reader.claim()); // claimed once
	CHECK_FALSE(reader.in_flight());
}

TEST_CASE("an ask during a read coalesces into it") {
	Feed feed;
	feed.open.store(false);
	Reader reader(INTERVAL, FakeRead{ &feed });
	CHECK(reader.ask(0));
	feed.reading.wait(false); // the worker is inside the read
	CHECK_FALSE(reader.ask(0));
	CHECK_FALSE(reader.ask(10 * INTERVAL));
	CHECK_FALSE(reader.due(10 * INTERVAL)); // one in flight
	CHECK_FALSE(reader.claim()); // not finished: nothing to claim
	feed.open.store(true);
	feed.open.notify_all();
	reader.wait_finished();
	CHECK(reader.claim());
	CHECK(reader.read_count() == 1);
	CHECK(feed.reads.load() == 1);
}

TEST_CASE("the next read is due an interval after the last was asked for, however long that read took") {
	Feed feed;
	// The read finishes 5 ms after it was asked for, and stamps its reading then.
	feed.clock.store(5'005'000);
	Reader reader(INTERVAL, FakeRead{ &feed });
	reader.refresh(5'000'000);
	reader.wait_finished();
	CHECK(reader.refresh(5'100'000)); // claims, and asks nothing: 0.1 s since the ask
	CHECK_FALSE(reader.in_flight());
	CHECK_FALSE(reader.refresh(5'800'000));
	CHECK_FALSE(reader.in_flight());
	reader.refresh(5'999'000); // the next sample, just under an interval after the last
	CHECK(reader.in_flight());
	reader.wait_finished();
	CHECK(reader.claim());
	CHECK(reader.in_force().value == 2);
}

TEST_CASE("a stop joins after the read in flight and forgets every reading") {
	Feed feed;
	feed.open.store(false);
	Reader reader(INTERVAL, FakeRead{ &feed });
	reader.ask(0);
	feed.reading.wait(false);
	std::atomic<bool> stopping{ false };
	std::atomic<bool> read_open_at_return{ true };
	std::thread stopper([&] {
		stopping.store(true);
		stopping.notify_all();
		reader.stop();
		// Whether the read was still in flight as the stop returned: never, where the stop joins after it.
		read_open_at_return.store(feed.reading.load());
	});
	stopping.wait(false);
	for (int turn = 0; turn < 1'000; ++turn) {
		std::this_thread::yield(); // gives a stop that does not wait the chance to return early
	}
	feed.open.store(true);
	feed.open.notify_all();
	stopper.join();
	CHECK_FALSE(read_open_at_return.load());
	CHECK(feed.reads.load() == 1);
	CHECK_FALSE(reader.started());
	CHECK_FALSE(reader.in_flight());
	CHECK(reader.read_count() == 0);
	CHECK(reader.in_force().taken_at_usec == -1);
	CHECK_FALSE(reader.claim());
	// A later ask starts it afresh, due at once.
	CHECK(reader.due(0));
	CHECK(reader.ask(0));
	reader.wait_finished();
	CHECK(reader.claim());
	CHECK(reader.in_force().value == 2);
}
