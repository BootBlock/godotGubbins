#pragma once

namespace gubbins::xr {

/// What decides whether the library loads before the engine starts OpenXR.
struct LoadSwitches {
	/// `gubbins/xr/enabled` (off by default).
	bool measure = false;
	/// `gubbins/modules/xr/enabled`.
	bool module = true;
	/// `xr/openxr/enabled`, the engine's own switch.
	bool openxr = false;
	/// Whether this is the editor, which never starts OpenXR for itself.
	bool editor = false;
};

/// Whether the library must load at the core level, so its OpenXR wrapper is registered before the engine makes the
/// OpenXR instance (at the servers level). A library loaded there cannot be loaded again without a restart, so every
/// project and every run that does not measure a headset keeps the scene level.
constexpr bool loads_early(const LoadSwitches &switches) {
	return switches.measure && switches.module && switches.openxr && !switches.editor;
}

} // namespace gubbins::xr
