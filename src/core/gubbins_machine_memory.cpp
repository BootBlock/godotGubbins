#include "core/gubbins_machine_memory.h"

#include <atomic>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/logic/memory_reading.h"

namespace gubbins {

namespace {

using logic::MemoryReading;

/// The main thread's state: the reading in force, the read on the pool and when the next is due.
struct State {
	MemoryReading in_force;
	logic::ReadSchedule schedule{ GubbinsMachineMemory::READ_INTERVAL_USEC };
	int64_t task = -1;
	// What the worker writes, published by `done` (release) and taken by the main thread (acquire).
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

void read_on_worker() {
	State &current = state();
	current.from_worker = read_platform();
	current.done.store(true, std::memory_order_release);
}

/// Waits for the read on the pool, which has finished or is about to, and forgets it.
void claim_task(State &current) {
	godot::WorkerThreadPool::get_singleton()->wait_for_task_completion(current.task);
	current.task = -1;
	current.schedule.finished();
}

/// Takes a finished read, and starts the next once the reading in force has aged past the interval.
const MemoryReading &refresh() {
	State &current = state();
	if (current.schedule.in_flight() && current.done.load(std::memory_order_acquire)) {
		claim_task(current);
		current.in_force = current.from_worker;
		current.done.store(false, std::memory_order_relaxed);
	}
	const int64_t now = static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	if (current.schedule.due(now, current.in_force.taken_at_usec)) {
		current.schedule.started();
		current.task = godot::WorkerThreadPool::get_singleton()->add_task(callable_mp_static(&read_on_worker), false,
				"Read machine memory");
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
	if (current.schedule.in_flight()) {
		claim_task(current);
	}
	current.in_force = MemoryReading{};
	current.from_worker = MemoryReading{};
	current.done.store(false, std::memory_order_relaxed);
}

} // namespace gubbins
