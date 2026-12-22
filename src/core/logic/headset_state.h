#pragma once

namespace gubbins::logic {

/// What the frame's own logic asks of a headset, with no engine call: its pace, and whether the player uses it. The
/// core's `HeadsetLink` extends it with what needs the engine. The main thread.
class HeadsetState {
public:
	virtual ~HeadsetState() = default;

	/// The headset's refresh interval in milliseconds, or 0 while no session runs or it is not known yet.
	virtual double interval_ms() const = 0;
	/// Whether a session runs without the player's focus (a dashboard is open, or the headset is off the head), so its
	/// frames are no measure of the game.
	virtual bool out_of_focus() const = 0;

protected:
	HeadsetState() = default;
	HeadsetState(const HeadsetState &) = default;
	HeadsetState &operator=(const HeadsetState &) = default;
};

/// Sets the headset the functions below answer for (null while none is measured). `set_headset_link` calls it.
void set_headset_state(const HeadsetState *state);

/// The headset's refresh interval in milliseconds, or 0 with no headset, no session or no interval known.
double headset_interval_ms();
/// Whether a headset's session runs without the player's focus, so what the game does now is no measure of it.
bool headset_unused();

} // namespace gubbins::logic
