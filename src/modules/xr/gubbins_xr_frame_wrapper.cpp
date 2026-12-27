#include "modules/xr/gubbins_xr_frame_wrapper.h"

#include <godot_cpp/classes/open_xr_interface.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/xr_server.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_host.h"
#include "core/headset_link.h"
#include "modules/xr/platform/display_clock.h"

namespace gubbins {

namespace {

std::int64_t now_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// The pointer the engine gave, passed on: the wrapper adds no structure.
uint64_t unchanged(void *next) {
	return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(next));
}

double runtime_refresh_rate() {
	const godot::Ref<godot::OpenXRInterface> openxr = godot::XRServer::get_singleton()->find_interface("OpenXR");
	return openxr.is_valid() ? static_cast<double>(openxr->get_display_refresh_rate()) : 0.0;
}

GubbinsXRFrameWrapper::RuntimeNames &held_names() {
	static GubbinsXRFrameWrapper::RuntimeNames held;
	return held;
}

} // namespace

xr::Headset &GubbinsXRFrameWrapper::headset() {
	static xr::Headset held;
	return held;
}

const GubbinsXRFrameWrapper::RuntimeNames &GubbinsXRFrameWrapper::names() {
	return held_names();
}

template <typename Function>
Function GubbinsXRFrameWrapper::call_of(const char *name) {
	return reinterpret_cast<Function>(static_cast<uintptr_t>(api_->get_instance_proc_addr(name)));
}

godot::Dictionary GubbinsXRFrameWrapper::_get_requested_extensions(uint64_t /*xr_version*/) {
	godot::Dictionary requested;
	if (const char *extension = xr::display_clock_extension()) {
		// The address of a bool makes the request optional; a null one would make it required.
		requested[extension] = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&clock_enabled_));
	}
	return requested;
}

void GubbinsXRFrameWrapper::_on_instance_created(uint64_t instance) {
	instance_ = reinterpret_cast<XrInstance>(static_cast<uintptr_t>(instance));
	api_ = get_openxr_api();
	api_->register_frame_info_extension(this);
	to_clock_ = clock_enabled_ ? call_of<PFN_xrVoidFunction>(xr::display_clock_call()) : nullptr;
	headset().set_clock(to_clock_ != nullptr);
	XrInstanceProperties properties{};
	properties.type = XR_TYPE_INSTANCE_PROPERTIES;
	const auto read = call_of<PFN_xrGetInstanceProperties>("xrGetInstanceProperties");
	if (read != nullptr && XR_SUCCEEDED(read(instance_, &properties))) {
		held_names().runtime = godot::String::utf8(properties.runtimeName);
		held_names().version = godot::String::num_uint64(XR_VERSION_MAJOR(properties.runtimeVersion)) + "." +
				godot::String::num_uint64(XR_VERSION_MINOR(properties.runtimeVersion)) + "." +
				godot::String::num_uint64(XR_VERSION_PATCH(properties.runtimeVersion));
	}
}

void GubbinsXRFrameWrapper::_on_instance_destroyed() {
	if (api_.is_valid()) {
		api_->unregister_frame_info_extension(this);
		api_.unref();
	}
	instance_ = XR_NULL_HANDLE;
	to_clock_ = nullptr;
	clock_enabled_ = false;
	headset().set_clock(false);
	held_names() = RuntimeNames();
	enter(xr::SessionState::NONE);
}

void GubbinsXRFrameWrapper::_on_session_created(uint64_t /*session*/) {
	XrSystemProperties properties{};
	properties.type = XR_TYPE_SYSTEM_PROPERTIES;
	const auto read = call_of<PFN_xrGetSystemProperties>("xrGetSystemProperties");
	if (read != nullptr && XR_SUCCEEDED(read(instance_, static_cast<XrSystemId>(api_->get_system_id()), &properties))) {
		held_names().system = godot::String::utf8(properties.systemName);
	}
}

void GubbinsXRFrameWrapper::_on_session_destroyed() {
	held_names().system = godot::String();
	enter(xr::SessionState::NONE);
}

void GubbinsXRFrameWrapper::enter(xr::SessionState state) {
	const bool runs = state >= xr::SessionState::SYNCHRONISED && state < xr::SessionState::STOPPING;
	headset().session(state, runs ? runtime_refresh_rate() : 0.0);
	announce_interval();
}

void GubbinsXRFrameWrapper::announce_interval() {
	// No link: the module has ended, and the engine ends its session after it.
	if (headset().take_interval_change() && headset_link() != nullptr) {
		// The frame's budget and cap follow the headset: what shows them reads them again.
		GubbinsHost::get_installed()->notify_changed();
	}
}

uint64_t GubbinsXRFrameWrapper::_set_frame_wait_info_and_get_next_pointer(void *next) {
	if (headset().held()) {
		headset().wait_begins(now_usec());
	}
	return unchanged(next);
}

void GubbinsXRFrameWrapper::_on_process() {
	if (!headset().reads_frames()) {
		return;
	}
	xr::WaitResult result;
	result.now_usec = now_usec();
	result.display_ns = api_->get_predicted_display_time();
	result.period_ns = api_->get_next_frame_time() - result.display_ns;
	result.should_render = api_->can_render();
	if (to_clock_ != nullptr && result.display_ns > 0) {
		result.display_usec = xr::display_ticks_usec(to_clock_, instance_, result.display_ns);
	}
	const std::uint64_t number = headset().wait_ends(result);
	announce_interval();
	if (number != 0) {
		// In the render thread's own order, as the engine passes its copy of the display time.
		godot::RenderingServer::get_singleton()->call_on_render_thread(
				callable_mp(this, &GubbinsXRFrameWrapper::number_frame).bind(number));
	}
}

void GubbinsXRFrameWrapper::_on_pre_render() {
	if (submit_.waiting()) {
		submit_.begin(now_usec());
	}
}

uint64_t GubbinsXRFrameWrapper::_set_frame_end_info_and_get_next_pointer(void *next) {
	if (submit_.waiting()) {
		const xr::SubmitTime time = submit_.end(now_usec());
		if (time.number != 0) {
			headset().submits().push(time);
		}
	}
	return unchanged(next);
}

bool GubbinsXRFrameWrapper::_on_event_polled(const void *event) {
	const auto *header = static_cast<const XrEventDataBaseHeader *>(event);
	if (header->type == XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB) {
		const auto *change = static_cast<const XrEventDataDisplayRefreshRateChangedFB *>(event);
		headset().rate(static_cast<double>(change->toDisplayRefreshRate));
		announce_interval();
	}
	// Never taken: the engine and every other wrapper still get the event.
	return false;
}

} // namespace gubbins
