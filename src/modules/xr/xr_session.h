#pragma once

#include <optional>

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/headset_link.h"
#include "modules/xr/logic/foveation.h"

namespace gubbins::xr {

/// The headset as the rest of the suite reaches it.
class SessionLink : public HeadsetLink {
public:
	double interval_ms() const override;
	bool out_of_focus() const override;
	godot::String describe(const GubbinsHost &host) const override;
};

/// The session's header: the runtime, the headset and the settings in force. Empty while no session runs; a setting of
/// the viewport is left out where the main window's viewport is not the one that draws the headset.
godot::Dictionary session_header();

/// What the engine makes of the foveation the project asks for, or nothing while no session runs or where the main
/// window's viewport is not the one that draws the headset.
std::optional<Foveation> foveation_now();
/// The text of `foveation`, a key for the host's translation.
const char *foveation_key(Foveation foveation);

} // namespace gubbins::xr
