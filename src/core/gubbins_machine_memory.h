#pragma once

#include <godot_cpp/classes/object.hpp>

#include "core/logic/memory_reading.h"

namespace gubbins {

/// The machine's system memory, and the one reader of it at run time.
///
/// Its figures are the physical memory (RAM) and the commit memory, each with its limit (`logic::MemoryReading`), from
/// `machine_memory::read`. The engine's own `OS.get_memory_info` does not serve: on Windows its `available` is the commit
/// limit, which never falls, and on Linux its `free` leaves out the cache of files.
///
/// A read is a system call, so it runs on a reader thread of the library's own, once a second while it is asked for: an
/// ask starts one where a second has passed since the last was asked for (`logic::ReadSchedule`, which keeps an asker
/// that reads once a second to a read each time). An ask takes the last finished reading: it never waits for a read in
/// flight, only claims one the worker has already finished. A reading is so at most about one interval of its readers
/// old. Until the first read has finished every figure is `UNKNOWN`. A worker thread that needs the physical memory once
/// calls `physical_now`, which pays the platform's call where it is.
class GubbinsMachineMemory : public godot::Object {
	GDCLASS(GubbinsMachineMemory, godot::Object)

protected:
	static void _bind_methods();

public:
	/// A figure not read yet, or that the platform does not give.
	static constexpr int64_t UNKNOWN = -1;
	/// The interval between two reads, in microseconds (`logic::ReadSchedule`).
	static constexpr int64_t READ_INTERVAL_USEC = 1'000'000;

	/// The machine's physical memory in bytes, or `UNKNOWN` before the first reading. The main thread.
	static int64_t physical_bytes();
	/// The physical memory that programs can take now, in bytes, or `UNKNOWN`. The main thread.
	static int64_t physical_free_bytes();
	/// The commit memory that the system can promise in all, in bytes, or `UNKNOWN` where it has no such limit. The main
	/// thread.
	static int64_t commit_limit_bytes();
	/// The commit memory that a new allocation can still take, in bytes, or `UNKNOWN`. The main thread.
	static int64_t commit_free_bytes();
	/// The whole reading in force. The main thread.
	static const logic::MemoryReading &reading();
	/// When the reading in force was taken (`Time.get_ticks_usec`), or `UNKNOWN` before the first. The main thread.
	static int64_t read_at_usec();
	/// The physical memory in bytes read now, or `UNKNOWN`: any thread, and it pays the platform's call.
	static int64_t physical_now();

	/// Stops the reader thread (after any read in flight) and forgets every reading; the library calls it as it unloads.
	static void shut_down();
};

} // namespace gubbins
