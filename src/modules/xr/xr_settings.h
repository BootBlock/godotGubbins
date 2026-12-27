#pragma once

#include "modules/xr/logic/load_rule.h"

namespace gubbins {

/// The module whose switch turns the headset's figures off.
inline constexpr const char *XR_MODULE = "xr";

namespace xr {

/// Turns the measurement of a headset on (off by default): it takes a restart, since the engine takes an OpenXR wrapper
/// only before it starts OpenXR.
inline constexpr const char *MEASURE_SETTING = "gubbins/xr/enabled";

/// The switches as the project and the engine have them now. Every setting is read with the fallback of its default, as
/// neither the module nor OpenXR has declared its own when the library loads.
LoadSwitches read_load_switches();
void declare_xr_settings();

} // namespace xr

} // namespace gubbins
