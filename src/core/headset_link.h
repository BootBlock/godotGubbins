#pragma once

#include <godot_cpp/variant/string.hpp>

#include "core/logic/headset_state.h"

namespace gubbins {

class GubbinsHost;

/// The headset as the core and every other module reach it, which the xr module registers while it measures one
/// (`set_headset_link`), so the frame's budget and cap, the hitches, the rules and the header of a capture follow the
/// headset without depending on that module. What needs no engine is asked through
/// `logic::HeadsetState`. The main thread.
class HeadsetLink : public logic::HeadsetState {
public:
	/// The runtime, the headset and its refresh rate in one line, its words translated by `host`; empty while no session
	/// runs.
	virtual godot::String describe(const GubbinsHost &host) const = 0;

protected:
	HeadsetLink() = default;
	HeadsetLink(const HeadsetLink &) = default;
	HeadsetLink &operator=(const HeadsetLink &) = default;
};

/// Registers the headset, here and for the engine-free logic (null while none is measured): its module
/// calls it as it starts and as it unloads.
void set_headset_link(HeadsetLink *link);
/// The headset, or null.
HeadsetLink *headset_link();

} // namespace gubbins
