#pragma once

#include <optional>

namespace gubbins::draw {

/// Engine state every view of a kind shares (a shader, a material, a mesh), made by the first user and freed by the
/// last, so nothing of the engine's outlives the views at unload. `State` makes its resources when constructed and
/// frees them when destroyed. One instance a kind, kept for the library's life (a function's static).
template <class State>
class SharedState {
public:
	/// Takes a use of the state, making it for the first user.
	const State &acquire() {
		if (users_++ == 0) {
			state_.emplace();
		}
		return *state_;
	}

	/// Gives a use back, freeing the state with the last.
	void release() {
		if (users_ > 0 && --users_ == 0) {
			state_.reset();
		}
	}

	/// The state, valid while the caller holds a use.
	const State &get() const { return *state_; }

private:
	std::optional<State> state_;
	int users_ = 0;
};

} // namespace gubbins::draw
