#pragma once

namespace gubbins::logic {

/// Whether each frame is a measure of the game: only one that both opened and closed with the game in use (a headset's
/// session has the player's focus, or no headset is measured). The engine learns of the focus before the mark that closes
/// a frame, so the state at that mark alone would take a frame drawn without it for the first one with it.
class MeasuredFrame {
public:
	/// Takes the state at the mark that closes one frame and opens the next. Returns whether the closed one is a measure.
	bool turn(bool in_use) {
		const bool measured = opened_in_use_ && in_use;
		opened_in_use_ = in_use;
		return measured;
	}

private:
	bool opened_in_use_ = true;
};

} // namespace gubbins::logic
