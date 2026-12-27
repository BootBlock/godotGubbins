#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/memory.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/headset_link.h"
#include "core/module_definition.h"
#include "modules/xr/gubbins_xr.h"
#include "modules/xr/gubbins_xr_frame_wrapper.h"
#include "modules/xr/xr_figures.h"
#include "modules/xr/xr_session.h"
#include "modules/xr/xr_settings.h"

namespace {

constexpr std::array<std::string_view, 1> XR_NEEDS{ "core" };

/// Whether the wrapper was registered at the core level.
bool wrapper_registered = false;

gubbins::xr::SessionLink &session_link() {
	static gubbins::xr::SessionLink held;
	return held;
}

bool xr_loads_early() {
	return gubbins::xr::loads_early(gubbins::xr::read_load_switches());
}

/// Registers the wrapper before the engine makes the OpenXR instance. The engine owns it from here on.
void start_xr_early() {
	GDREGISTER_INTERNAL_CLASS(gubbins::GubbinsXRFrameWrapper);
	memnew(gubbins::GubbinsXRFrameWrapper)->register_extension_wrapper();
	wrapper_registered = true;
}

void register_xr_classes() {
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsXR);
	gubbins::xr::declare_xr_settings();
	const gubbins::xr::LoadState state = gubbins::xr::load_state(gubbins::xr::read_load_switches());
	// A switch turned on since the library loaded takes a restart: what counts is the wrapper.
	gubbins::GubbinsXRFrameWrapper::headset().set_load(
			state == gubbins::xr::LoadState::MEASURES && !wrapper_registered ? gubbins::xr::LoadState::MEASURE_OFF : state);
}

void start_xr() {
	gubbins::register_figure_family(gubbins::XR_MODULE, gubbins::xr::xr_family());
	if (wrapper_registered) {
		gubbins::set_headset_link(&session_link());
	}
}

void unload_xr() {
	gubbins::set_headset_link(nullptr);
	gubbins::unregister_figure_family(gubbins::xr::xr_family());
	wrapper_registered = false;
}

} // namespace

/// XR: a headset's frames as the game and its OpenXR runtime time them, its session and its frame budget; nothing but
/// registered names unless the project measures a headset (`gubbins/xr/enabled`).
const gubbins::ModuleDefinition gubbins_module_xr{
	{ gubbins::XR_MODULE, XR_NEEDS, true },
	&register_xr_classes,
	&unload_xr,
	&start_xr,
	&xr_loads_early,
	&start_xr_early,
};
