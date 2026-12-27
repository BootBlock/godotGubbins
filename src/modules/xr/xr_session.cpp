#include "modules/xr/xr_session.h"

#include <array>
#include <cstddef>

#include <godot_cpp/classes/open_xr_interface.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/xr_server.hpp>

#include "core/gubbins_host.h"
#include "core/running_tree.h"
#include "modules/xr/gubbins_xr_frame_wrapper.h"

namespace gubbins::xr {

namespace {

constexpr std::array<const char *, 8> STATE_NAMES{ "none", "idle", "ready", "synchronised", "visible", "focused",
	"stopping", "lost" };

constexpr std::array<const char *, 6> FOVEATION_KEYS{
	"The project asks for no foveation.",
	"The runtime's foveation is on.",
	"Godot's own foveation pattern is on. The foveation level does nothing here.",
	"Foveation is off: set the headset viewport's vrs_mode to VRS_XR.",
	"Foveation is off: the runtime offers none for this renderer. Godot's own pattern needs Forward+ or Mobile, and the "
	"headset viewport's vrs_mode set to VRS_XR.",
	"Foveation may be off: Forward+ does not take the runtime's foveation.",
};

godot::Ref<godot::OpenXRInterface> openxr_interface() {
	return godot::XRServer::get_singleton()->find_interface("OpenXR");
}

/// How the engine's rendering driver `name` can take foveation.
FoveationDriver foveation_driver(const godot::String &name) {
	if (name == "vulkan") {
		return FoveationDriver::VULKAN;
	}
	return name.begins_with("opengl3") ? FoveationDriver::OPENGL : FoveationDriver::OTHER;
}

/// The main window's viewport, where it draws the headset.
godot::Viewport *headset_viewport() {
	godot::SceneTree *tree = running_tree();
	godot::Window *root = tree != nullptr ? tree->get_root() : nullptr;
	return root != nullptr && root->is_using_xr() ? root : nullptr;
}

} // namespace

double SessionLink::interval_ms() const {
	return GubbinsXRFrameWrapper::headset().interval_ms();
}

bool SessionLink::out_of_focus() const {
	const Headset &headset = GubbinsXRFrameWrapper::headset();
	return headset.running() && !headset.focused();
}

godot::String SessionLink::describe(const GubbinsHost &host) const {
	const Headset &headset = GubbinsXRFrameWrapper::headset();
	if (!headset.running()) {
		return godot::String();
	}
	const GubbinsXRFrameWrapper::RuntimeNames &names = GubbinsXRFrameWrapper::names();
	godot::String text = names.runtime + godot::String(" ") + names.version + godot::String(", ") + names.system;
	if (headset.refresh_rate() > 0.0) {
		text += ", " + host.translate_filled("{rate} Hz", { { "rate", godot::String::num(headset.refresh_rate(), 1) } });
	}
	return text;
}

godot::Dictionary session_header() {
	godot::Dictionary header;
	const Headset &headset = GubbinsXRFrameWrapper::headset();
	const godot::Ref<godot::OpenXRInterface> openxr = openxr_interface();
	if (!headset.running() || openxr.is_null()) {
		return header;
	}
	const GubbinsXRFrameWrapper::RuntimeNames &names = GubbinsXRFrameWrapper::names();
	header["runtime"] = names.runtime;
	header["runtime_version"] = names.version;
	header["system"] = names.system;
	header["state"] = STATE_NAMES[static_cast<std::size_t>(headset.state())];
	header["refresh_rate"] = headset.refresh_rate();
	header["refresh_rates"] = openxr->get_available_display_refresh_rates();
	header["target_size"] = openxr->get_render_target_size();
	header["target_size_multiplier"] = openxr->get_render_target_size_multiplier();
	header["blend_mode"] = static_cast<int64_t>(openxr->get_environment_blend_mode());
	header["foveation_supported"] = openxr->is_foveation_supported();
	header["foveation_level"] = openxr->get_foveation_level();
	header["foveation_dynamic"] = openxr->get_foveation_dynamic();
	if (const godot::Viewport *viewport = headset_viewport()) {
		header["scaling_mode"] = static_cast<int64_t>(viewport->get_scaling_3d_mode());
		header["scaling_scale"] = viewport->get_scaling_3d_scale();
		header["msaa"] = static_cast<int64_t>(viewport->get_msaa_3d());
		header["vrs_mode"] = static_cast<int64_t>(viewport->get_vrs_mode());
	}
	return header;
}

std::optional<Foveation> foveation_now() {
	const godot::Ref<godot::OpenXRInterface> openxr = openxr_interface();
	const godot::Viewport *viewport = headset_viewport();
	if (!GubbinsXRFrameWrapper::headset().running() || openxr.is_null() || viewport == nullptr) {
		return std::nullopt;
	}
	godot::RenderingServer *rendering = godot::RenderingServer::get_singleton();
	FoveationAsk ask;
	ask.level = static_cast<std::int32_t>(openxr->get_foveation_level());
	const godot::String driver = rendering->get_current_rendering_driver_name();
	// The engine asks for a foveated swapchain on these two alone (not on OpenGL ES or ANGLE), whatever it says it supports.
	ask.runtime = openxr->is_foveation_supported() && (driver == "vulkan" || driver == "opengl3");
	ask.viewport = viewport->get_vrs_mode() == godot::Viewport::VRS_XR;
	ask.driver = foveation_driver(driver);
	ask.forward_plus = rendering->get_current_rendering_method() == "forward_plus";
	return foveation_of(ask);
}

const char *foveation_key(Foveation foveation) {
	return FOVEATION_KEYS[static_cast<std::size_t>(foveation)];
}

} // namespace gubbins::xr
