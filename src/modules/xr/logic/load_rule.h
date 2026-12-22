#pragma once

#include <cstdint>

namespace gubbins::xr {

/// What decides whether the library loads before the engine starts OpenXR.
struct LoadSwitches {
	/// `gubbins/xr/enabled` (off by default).
	bool measure = false;
	/// `gubbins/modules/xr/enabled`.
	bool module = true;
	/// `xr/openxr/enabled`, the engine's own switch.
	bool openxr = false;
	/// Whether this is the editor, which does not start OpenXR for itself by default.
	bool editor = false;
};

/// Whether this run measures a headset, or the first switch that says it does not.
enum class LoadState : std::uint8_t { MODULE_OFF, MEASURE_OFF, EDITOR, OPENXR_OFF, MEASURES };

constexpr LoadState load_state(const LoadSwitches &switches) {
	if (!switches.module) {
		return LoadState::MODULE_OFF;
	}
	if (!switches.measure) {
		return LoadState::MEASURE_OFF;
	}
	if (switches.editor) {
		return LoadState::EDITOR;
	}
	return switches.openxr ? LoadState::MEASURES : LoadState::OPENXR_OFF;
}

/// Whether the library must load at the core level, so its OpenXR wrapper is registered before the engine makes the
/// OpenXR instance (at the servers level). A library loaded there cannot be loaded again without a restart, so every
/// project and every run that does not measure a headset keeps the scene level.
constexpr bool loads_early(const LoadSwitches &switches) {
	return load_state(switches) == LoadState::MEASURES;
}

} // namespace gubbins::xr
