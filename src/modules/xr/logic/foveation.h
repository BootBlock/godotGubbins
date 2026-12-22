#pragma once

#include <cstdint>

namespace gubbins::xr {

/// What the project asks of foveation and what it draws with.
struct FoveationAsk {
	/// `OpenXRInterface.foveation_level` (0: off).
	std::int32_t level = 0;
	/// Whether the runtime offers the `XR_FB_foveation` extensions.
	bool runtime = false;
	/// Whether the headset's viewport has `vrs_mode` set to `VRS_XR`.
	bool viewport = false;
	/// Whether the renderer draws with Vulkan, and whether it is Forward+.
	bool vulkan = false;
	bool forward_plus = false;
};

/// Whether the engine applies foveation, or the first thing that keeps the asked one off.
enum class Foveation : std::uint8_t {
	NOT_ASKED,
	/// Asked of the runtime, and nothing known keeps it off.
	APPLIED,
	/// Godot's own pattern applies (`vrs_min_radius`, `vrs_strength`); the level does nothing.
	ENGINE_PATTERN,
	/// On Vulkan nothing applies while the viewport's `vrs_mode` is not `VRS_XR`.
	VIEWPORT_OFF,
	/// The runtime offers no foveation and the viewport asks for none.
	RUNTIME_WITHOUT,
	/// Forward+ takes no density map of the runtime's, so the asked level may not apply.
	FORWARD_PLUS,
};

/// Read from Godot 4.8's source, not from a run: the engine reports none of it.
constexpr Foveation foveation_of(const FoveationAsk &ask) {
	if (ask.level <= 0 && !ask.viewport) {
		return Foveation::NOT_ASKED;
	}
	if (!ask.runtime) {
		return ask.viewport ? Foveation::ENGINE_PATTERN : Foveation::RUNTIME_WITHOUT;
	}
	if (ask.level <= 0) {
		return Foveation::NOT_ASKED;
	}
	if (ask.vulkan && !ask.viewport) {
		return Foveation::VIEWPORT_OFF;
	}
	return ask.vulkan && ask.forward_plus ? Foveation::FORWARD_PLUS : Foveation::APPLIED;
}

} // namespace gubbins::xr
