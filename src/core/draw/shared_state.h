#pragma once

#include <optional>

#include <godot_cpp/core/error_macros.hpp>

#include "core/logic/probe_counts.h"

namespace gubbins::draw {

/// Engine state every view of a kind shares (a shader, a material, a mesh), made by the first user and freed by the
/// last, so nothing of the engine's outlives the views at unload. `State` makes its resources when constructed and
/// frees them when destroyed. One instance a kind, kept for the library's life (a function's static).
template <class State>
class SharedState {
public:
	/// Takes a use of the state, making it for the first user.
	const State &acquire() {
		if (users_.acquire() == logic::ProbeChange::TURNED_ON) {
			state_.emplace();
		}
		return *state_;
	}

	/// Gives a use back, freeing the state with the last. A use given back that was never taken is reported and
	/// changes nothing.
	void release() {
		const logic::ProbeChange change = users_.release();
		ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
				"SharedState: release was called more often than acquire.");
		if (change == logic::ProbeChange::TURNED_OFF) {
			state_.reset();
		}
	}

	/// The state, valid while the caller holds a use.
	const State &get() const { return *state_; }

private:
	std::optional<State> state_;
	logic::ProbeCount users_;
};

} // namespace gubbins::draw
