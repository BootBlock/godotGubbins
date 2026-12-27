#pragma once

#include <cstdint>
#include <memory>

#include "modules/counters/logic/counter_reading.h"

namespace gubbins::counters {

/// The platform's reader of the counters: one file a platform (`counters_windows.cpp`, `counters_linux.cpp`, and
/// `counters_unsupported.cpp` for any other), chosen by the build, and the only place a platform's calls are made. A
/// failure is data (a reason and the platform's status), never an error raised.
///
/// The reader is the counters worker's alone: it opens what a counter needs (a system library, a query) at the first
/// read that needs it, keeps it open between reads, and closes it in `close` or as it goes.
class CounterPlatform {
public:
	CounterPlatform();
	~CounterPlatform();
	CounterPlatform(const CounterPlatform &) = delete;
	CounterPlatform &operator=(const CounterPlatform &) = delete;

	/// Reads each counter of `request.mask` into `reading`, and leaves every other counter as it is; a rate's span
	/// runs from the last read of it.
	void read(const CounterRequest &request, CounterReading &reading);
	/// Closes whatever the reads opened; the next read opens it again.
	void close();

private:
	struct State;
	std::unique_ptr<State> state_;
};

/// The process's private bytes now, or below zero where the platform cannot say: any thread, and it pays the
/// platform's call where it is.
std::int64_t private_bytes_now();

/// The bytes that the C runtimes' heaps have allocated now (this library's and the engine's), or below zero where the
/// platform has no such count. An allocation of any size moves it by its size at once, where the private bytes move
/// in steps of the system's. Any thread. It walks the blocks of the heaps, and other threads may wait to allocate
/// while it does: for a check, never for a frame.
std::int64_t heap_bytes_now();

/// A process's processor time (user and kernel, in seconds) and its I/O operations of all time, or why they could not
/// be read.
struct ProcessUse {
	double processor_seconds = 0.0;
	std::int64_t operations = 0;
	CounterReason reason = CounterReason::NOT_READ_YET;
	std::int64_t status = 0;
};

/// The processor time and I/O operations of the process `pid` now: any thread, and it pays the platform's calls.
ProcessUse read_process(std::int64_t pid);

} // namespace gubbins::counters
