#include "core/gubbins_machine_memory.h"

#include <atomic>
#include <thread>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/logic/memory_reading.h"

namespace gubbins {

namespace {

using logic::MemoryReading;

/// The main thread's state: the reading in force, when the next read is due, and the reader thread with what it hands
/// over. The reader is one thread of the library's own, started at the first ask and stopped as the library unloads:
/// asking it for a read is an atomic store and a wake, so a due read costs the main thread a few microseconds (the
/// engine's worker pool cost 15 to 50 us an ask on CI runners, to make the task and claim it).
struct State {
	MemoryReading in_force;
	logic::ReadSchedule schedule{ GubbinsMachineMemory::READ_INTERVAL_USEC };
	std::thread reader;
	// Set by the main thread to ask for a read (or to stop), cleared by the reader as it starts one.
	std::atomic<bool> asked{ false };
	std::atomic<bool> stopping{ false };
	// What the reader writes, published by `done` (release) and taken by the main thread (acquire).
	MemoryReading from_worker;
	std::atomic<bool> done{ false };
};

State &state() {
	static State instance;
	return instance;
}

int64_t figure(const godot::Dictionary &info, const char *key) {
	return static_cast<int64_t>(info.get(key, MemoryReading::UNKNOWN));
}

MemoryReading read_platform() {
	const godot::Dictionary info = godot::OS::get_singleton()->get_memory_info();
	return MemoryReading::of(figure(info, "physical"), figure(info, "free"), figure(info, "available"),
			static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
}

/// The reader thread: waits to be asked, reads, hands the reading over, until asked to stop.
void run_reader() {
	State &current = state();
	while (true) {
		current.asked.wait(false);
		// Cleared before the stop is read: `shut_down` sets the stop before it asks, so an ask this clears is never
		// a stop this misses.
		current.asked.store(false);
		if (current.stopping.load()) {
			return;
		}
		current.from_worker = read_platform();
		current.done.store(true, std::memory_order_release);
	}
}

const MemoryReading &refresh() {
	State &current = state();
	if (current.schedule.in_flight() && current.done.load(std::memory_order_acquire)) {
		current.in_force = current.from_worker;
		current.done.store(false, std::memory_order_relaxed);
		current.schedule.finished();
	}
	const int64_t now = static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	if (current.schedule.due(now, current.in_force.taken_at_usec)) {
		current.schedule.started();
		if (!current.reader.joinable()) {
			current.stopping.store(false, std::memory_order_relaxed);
			current.reader = std::thread(&run_reader);
		}
		current.asked.store(true);
		current.asked.notify_one();
	}
	return current.in_force;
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
	State &current = state();
	if (current.reader.joinable()) {
		current.stopping.store(true);
		current.asked.store(true);
		current.asked.notify_one();
		current.reader.join();
	}
	current.asked.store(false, std::memory_order_relaxed);
	current.schedule.finished();
	current.in_force = MemoryReading{};
	current.from_worker = MemoryReading{};
	current.done.store(false, std::memory_order_relaxed);
}

} // namespace gubbins
