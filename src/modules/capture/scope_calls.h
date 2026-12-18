#pragma once

#include <atomic>

#include <godot_cpp/variant/string_name.hpp>

namespace gubbins::capture {

/// Whether the cost scopes record now: the one switch every begin and end tests first, so past its call a scope costs
/// one branch while nothing holds the recording (and always while the capture module is off).
inline std::atomic<bool> recording{ false };

/// A begin and an end while recording: what `begin_scope` and `end_scope` call past the switch.
void begin_recorded(const godot::StringName &name);
void end_recorded();

/// Opens the cost scope `name` on the calling thread; scopes nest, each closed by `end_scope`.
inline void begin_scope(const godot::StringName &name) {
	if (recording.load(std::memory_order_relaxed)) {
		begin_recorded(name);
	}
}

/// Closes the innermost cost scope open on the calling thread.
inline void end_scope() {
	if (recording.load(std::memory_order_relaxed)) {
		end_recorded();
	}
}

} // namespace gubbins::capture
