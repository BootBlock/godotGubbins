#include "core/gubbins_machine_memory.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/logic/memory_reading.h"
#include "core/logic/worker_reading.h"

namespace gubbins {

namespace {

using logic::MemoryReading;

int64_t figure(const godot::Dictionary &info, const char *key) {
	return static_cast<int64_t>(info.get(key, MemoryReading::UNKNOWN));
}

MemoryReading read_platform() {
	const godot::Dictionary info = godot::OS::get_singleton()->get_memory_info();
	return MemoryReading::of(figure(info, "physical"), figure(info, "free"), figure(info, "available"),
			static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
}

/// The reader's read, on its worker thread.
void read_into(MemoryReading &reading) {
	reading = read_platform();
}

using Reader = logic::WorkerReading<MemoryReading, void (*)(MemoryReading &)>;

/// The one reader: a thread of the library's own, started at the first ask and stopped as the library unloads. Asking
/// it for a read is an atomic store and a wake, so a due read costs the main thread a few microseconds (the engine's
/// worker pool cost 15 to 50 us an ask on CI runners, to make the task and claim it).
Reader &reader() {
	static Reader instance(GubbinsMachineMemory::READ_INTERVAL_USEC, &read_into);
	return instance;
}

const MemoryReading &refresh() {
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
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("in_use_bytes"), &GubbinsMachineMemory::in_use_bytes);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("available_bytes"),
			&GubbinsMachineMemory::available_bytes);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("read_at_usec"), &GubbinsMachineMemory::read_at_usec);
	ClassDB::bind_static_method("GubbinsMachineMemory", D_METHOD("physical_now"), &GubbinsMachineMemory::physical_now);
	BIND_CONSTANT(UNKNOWN);
	BIND_CONSTANT(READ_INTERVAL_USEC);
}

int64_t GubbinsMachineMemory::physical_bytes() {
	return refresh().physical;
}

int64_t GubbinsMachineMemory::in_use_bytes() {
	return refresh().in_use;
}

int64_t GubbinsMachineMemory::available_bytes() {
	return refresh().available;
}

int64_t GubbinsMachineMemory::read_at_usec() {
	const int64_t taken = refresh().taken_at_usec;
	return taken >= 0 ? taken : UNKNOWN;
}

int64_t GubbinsMachineMemory::physical_now() {
	return read_platform().physical;
}

void GubbinsMachineMemory::shut_down() {
	reader().stop();
}

} // namespace gubbins
