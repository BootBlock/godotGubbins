#pragma once

#include <cstdint>
#include <string>

#include "core/logic/worker_reading.h"
#include "modules/counters/logic/counter_reading.h"
#include "modules/counters/platform/counters_platform.h"

namespace gubbins::counters {

/// The one reader of the machine's and the process's counters: a worker thread of its own (`logic::WorkerReading`)
/// reads the platform once a second (`logic::ReadSchedule`), and only the counters some reader holds, so nothing is
/// read, and no thread started, while no counter figure is held. The main thread's: a feed holds its counters while its
/// reader holds it, and its sample claims the finished reading and asks for the next; it never waits for a read.
///
/// A counter whose hold begins reads not read yet until a reading of it arrives, and a rate's first reading after
/// that is never shown (`RateDiscard`); a counter let go by its last holder reads not read yet.
class CounterReader {
public:
	CounterReader();
	CounterReader(const CounterReader &) = delete;
	CounterReader &operator=(const CounterReader &) = delete;

	/// The module's reader.
	static CounterReader &shared();

	/// Holds each counter of `mask` once more; an adapter counter's first hold reads which adapter the engine renders
	/// with (its name and vendor), for the worker to find.
	void hold(CounterMask mask);
	/// Lets go of one hold of each counter of `mask`.
	void release(CounterMask mask);
	/// Claims the reading the worker finished, if any, then asks for the next where one is due at `now_usec`
	/// (`Time.get_ticks_usec`) and a counter is held.
	void refresh(std::int64_t now_usec);
	/// Claims the reading the worker finished, if any, asking for none.
	void claim();

	/// The reading in force.
	const CounterReading &reading() const { return worker_.in_force(); }
	/// The counters held now.
	CounterMask held() const { return holds_.held(); }
	/// Whether its worker has started (by the first ask, so by the first hold that was sampled).
	bool running() const { return worker_.started(); }
	/// The reads its worker finished since the library loaded.
	std::int64_t read_count() const { return worker_.read_count(); }

	/// Stops the worker (after any read in flight), closes what the platform's reads opened and forgets every hold;
	/// the module calls it as the library unloads.
	void shut_down();

private:
	/// The worker's read: the request's counters, read by the platform, each rate's first after its hold dropped.
	struct Read {
		CounterReader *reader;
		void operator()(CounterReading &reading) const { reader->read(reading); }
	};

	void read(CounterReading &reading);

	/// The engine's adapter as the platform looks for it: never shown, written out or stored.
	struct EngineAdapter {
		std::wstring name;
		std::wstring vendor;
	};

	/// The main thread's.
	HoldMask holds_;
	/// The engine's adapter, read at an adapter counter's first hold.
	EngineAdapter engine_adapter_;
	/// What the next read is asked for, written only while no read is in flight; its adapter's views
	/// `request_adapter_`.
	CounterRequest request_;
	EngineAdapter request_adapter_;
	/// The worker's.
	CounterPlatform platform_;
	RateDiscard discard_;
	logic::WorkerReading<CounterReading, Read> worker_;
};

} // namespace gubbins::counters
