#include "core/gubbins_machine_memory.h"

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/logic/worker_reading.h"
#include "core/platform/machine_memory.h"

namespace gubbins {

namespace {

struct TimedReading {
	logic::MemoryReading memory;
	/// When it was taken (`Time.get_ticks_usec`), or below zero for none.
	int64_t taken_at_usec = -1;
};

/// The reader's read, on its worker thread.
void read_into(TimedReading &reading) {
	reading.memory = machine_memory::read();
	reading.taken_at_usec = static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

using Reader = logic::WorkerReading<TimedReading, void (*)(TimedReading &)>;

/// The one reader: a thread of the library's own, started at the first ask and stopped as the library unloads. Asking
/// it for a read is an atomic store and a wake, so a due read costs the main thread a few microseconds (the engine's
/// worker pool cost 15 to 50 us an ask on CI runners, to make the task and claim it).
Reader &reader() {
	static Reader instance(GubbinsMachineMemory::READ_INTERVAL_USEC, &read_into);
	return instance;
}

const TimedReading &refresh() {
	Reader &current = reader();
	current.refresh(static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
	return current.in_force();
}

} // namespace

void GubbinsMachineMemory::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("physical_bytes"),
			&GubbinsMachineMemory::physical_bytes);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("physical_free_bytes"),
			&GubbinsMachineMemory::physical_free_bytes);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("commit_limit_bytes"),
			&GubbinsMachineMemory::commit_limit_bytes);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("commit_free_bytes"),
			&GubbinsMachineMemory::commit_free_bytes);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("read_at_usec"), &GubbinsMachineMemory::read_at_usec);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("physical_now"), &GubbinsMachineMemory::physical_now);
	BIND_CONSTANT(UNKNOWN);
	BIND_CONSTANT(READ_INTERVAL_USEC);
}

const logic::MemoryReading &GubbinsMachineMemory::reading() {
	return refresh().memory;
}

int64_t GubbinsMachineMemory::physical_bytes() {
	return refresh().memory.physical;
}

int64_t GubbinsMachineMemory::physical_free_bytes() {
	return refresh().memory.physical_free;
}

int64_t GubbinsMachineMemory::commit_limit_bytes() {
	return refresh().memory.commit_limit;
}

int64_t GubbinsMachineMemory::commit_free_bytes() {
	return refresh().memory.commit_free;
}

int64_t GubbinsMachineMemory::read_at_usec() {
	const int64_t taken = refresh().taken_at_usec;
	return taken >= 0 ? taken : UNKNOWN;
}

int64_t GubbinsMachineMemory::physical_now() {
	return machine_memory::read().physical;
}

void GubbinsMachineMemory::shut_down() {
	reader().stop();
}

} // namespace gubbins
