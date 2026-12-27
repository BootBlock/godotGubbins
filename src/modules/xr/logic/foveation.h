#pragma once

#include <cstdint>

namespace gubbins::xr {

/// How the renderer in force can take foveation.
enum class FoveationDriver : std::uint8_t {
	/// The runtime's density map, or Godot's own pattern, through the viewport's `vrs_mode`.
	VULKAN,
	/// The runtime scales the swapchain itself; the renderer has no variable rate shading of its own.
	OPENGL,
	/// Direct3D 12 and Metal: Godot's own pattern alone. The engine asks the runtime for no foveated swapchain there, and
	/// still says that foveation is supported.
	OTHER,
};

/// What the project asks of foveation and what it draws with.
struct FoveationAsk {
	/// `OpenXRInterface.foveation_level` (0: off).
	std::int32_t level = 0;
	/// Whether the runtime offers the `XR_FB_foveation` extensions.
	bool runtime = false;
	/// Whether the headset's viewport has `vrs_mode` set to `VRS_XR`.
	bool viewport = false;
	FoveationDriver driver = FoveationDriver::VULKAN;
	/// Whether the renderer is Forward+.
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
	/// The runtime offers none for this renderer, and Godot's own pattern is not asked for or not possible.
	RUNTIME_WITHOUT,
	/// Forward+ takes no density map of the runtime's, so the asked level may not apply.
	FORWARD_PLUS,
};

/// Read from Godot 4.8's source, not from a run: the engine reports none of it.
constexpr Foveation foveation_of(const FoveationAsk &ask) {
	if (ask.level <= 0 && !ask.viewport) {
		return Foveation::NOT_ASKED;
	}
	if (!ask.runtime || ask.driver == FoveationDriver::OTHER) {
		return ask.viewport && ask.driver != FoveationDriver::OPENGL ? Foveation::ENGINE_PATTERN :
																	   Foveation::RUNTIME_WITHOUT;
	}
	if (ask.level <= 0) {
		return Foveation::NOT_ASKED;
	}
	if (ask.driver == FoveationDriver::OPENGL) {
		return Foveation::APPLIED;
	}
	if (!ask.viewport) {
		return Foveation::VIEWPORT_OFF;
	}
	return ask.forward_plus ? Foveation::FORWARD_PLUS : Foveation::APPLIED;
}

} // namespace gubbins::xr
