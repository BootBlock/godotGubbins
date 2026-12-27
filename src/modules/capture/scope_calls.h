#pragma once

#include <atomic>
#include <cstdint>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gubbins::capture {

/// Whether the cost scopes record now: the one switch every call of a scope tests first, so past its call a scope costs
/// one branch while nothing holds the recording (and always while the capture module is off).
inline std::atomic<bool> recording{ false };

/// Each call of a scope while recording: what the calls below make past the switch.
void begin_recorded(const godot::StringName &name, const godot::Object *subject);
void elements_recorded(std::int64_t count);
void end_recorded();
void end_with_recorded(const godot::Variant &result);
void end_with_hash_recorded(std::int64_t result_hash);

/// Opens the cost scope `name` on the calling thread; scopes nest, each closed by `end_scope`.
inline void begin_scope(const godot::StringName &name) {
	if (recording.load(std::memory_order_relaxed)) {
		begin_recorded(name, nullptr);
	}
}

/// Opens the cost scope `name` on the calling thread, working for the object `subject` (null for none).
inline void begin_scope_for(const godot::StringName &name, const godot::Object *subject) {
	if (recording.load(std::memory_order_relaxed)) {
		begin_recorded(name, subject);
	}
}

/// Notes that the innermost cost scope open on the calling thread works on `count` elements.
inline void scope_elements(std::int64_t count) {
	if (recording.load(std::memory_order_relaxed)) {
		elements_recorded(count);
	}
}

/// Closes the innermost cost scope open on the calling thread.
inline void end_scope() {
	if (recording.load(std::memory_order_relaxed)) {
		end_recorded();
	}
}

/// Closes the innermost cost scope open on the calling thread, noting `result` by its hash, taken only while recording.
inline void end_scope_with(const godot::Variant &result) {
	if (recording.load(std::memory_order_relaxed)) {
		end_with_recorded(result);
	}
}

/// Closes the innermost cost scope open on the calling thread, noting its result by a hash of the caller's own.
inline void end_scope_with_hash(std::int64_t result_hash) {
	if (recording.load(std::memory_order_relaxed)) {
		end_with_hash_recorded(result_hash);
	}
}

} // namespace gubbins::capture
