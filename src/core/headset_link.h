#pragma once

#include <godot_cpp/variant/string.hpp>

namespace gubbins {

class GubbinsHost;

/// The headset as the core and every other module reach it, which the xr module registers while it measures one
/// (`set_headset_link`), so the frame's budget and cap, the hitches, the rules and the header of a capture follow the
/// headset without depending on that module. The main thread.
class HeadsetLink {
public:
	virtual ~HeadsetLink() = default;

	/// The headset's refresh interval in milliseconds, or 0 while no session runs or it is not known yet.
	virtual double interval_ms() const = 0;
	/// Whether a session runs without the player's focus (a dashboard is open, or the headset is off the head), so its
	/// frames are no measure of the game.
	virtual bool out_of_focus() const = 0;
	/// The runtime, the headset and its refresh rate in one line, its words translated by `host`; empty while no session
	/// runs.
	virtual godot::String describe(const GubbinsHost &host) const = 0;

protected:
	HeadsetLink() = default;
	HeadsetLink(const HeadsetLink &) = default;
	HeadsetLink &operator=(const HeadsetLink &) = default;
};

/// Registers the headset (null while none is measured): its module calls it as it starts and as it unloads.
void set_headset_link(HeadsetLink *link);
/// The headset, or null.
HeadsetLink *headset_link();

} // namespace gubbins
