#pragma once

#include <cstdint>

#include <openxr/openxr.h>

#include <godot_cpp/classes/open_xr_extension_wrapper.hpp>
#include <godot_cpp/classes/open_xrapi_extension.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/xr/logic/headset.h"

namespace gubbins {

/// The suite's place in the engine's OpenXR frame loop: it reads the clock around the engine's calls and hands the times
/// to the headset's state (`xr::Headset`), which every reader reads. It changes nothing: each structure is passed on as
/// it came, and the one extension it asks for (the runtime's time conversion) is optional.
///
/// It is made and registered at the core level, only for a run that measures a headset; the engine owns it from then on
/// and deletes it as its OpenXR module ends. While no reader holds the headset, each hook ends at one test.
class GubbinsXRFrameWrapper : public godot::OpenXRExtensionWrapper {
	GDCLASS(GubbinsXRFrameWrapper, godot::OpenXRExtensionWrapper)

protected:
	static void _bind_methods() {}

public:
	/// The headset the wrapper feeds, for the library's life.
	static xr::Headset &headset();

	/// What the runtime says of itself, read as the instance and the session start; empty while neither runs.
	struct RuntimeNames {
		godot::String runtime;
		godot::String version;
		godot::String system;
	};
	static const RuntimeNames &names();

	godot::Dictionary _get_requested_extensions(uint64_t xr_version) override;
	void _on_instance_created(uint64_t instance) override;
	void _on_instance_destroyed() override;
	void _on_session_created(uint64_t session) override;
	void _on_session_destroyed() override;

	void _on_state_idle() override { enter(xr::SessionState::IDLE); }
	void _on_state_ready() override { enter(xr::SessionState::READY); }
	void _on_state_synchronized() override { enter(xr::SessionState::SYNCHRONISED); }
	void _on_state_visible() override { enter(xr::SessionState::VISIBLE); }
	void _on_state_focused() override { enter(xr::SessionState::FOCUSED); }
	void _on_state_stopping() override { enter(xr::SessionState::STOPPING); }
	void _on_state_loss_pending() override { enter(xr::SessionState::LOST); }
	void _on_state_exiting() override { enter(xr::SessionState::LOST); }

	/// Just before `xrWaitFrame`, on the main thread.
	uint64_t _set_frame_wait_info_and_get_next_pointer(void *next) override;
	/// Just after it and the engine's update of the head's pose, on the main thread.
	void _on_process() override;
	/// Just after `xrBeginFrame`, on the render thread.
	void _on_pre_render() override;
	/// Just before `xrEndFrame` of a frame with something to show, on the render thread.
	uint64_t _set_frame_end_info_and_get_next_pointer(void *next) override;
	bool _on_event_polled(const void *event) override;

private:
	template <typename Function>
	Function call_of(const char *name);
	void enter(xr::SessionState state);
	void announce_interval();
	/// The main thread's number for the next frame the render thread draws.
	void number_frame(uint64_t number) { submit_.frame(number); }

	godot::Ref<godot::OpenXRAPIExtension> api_;
	XrInstance instance_ = XR_NULL_HANDLE;
	/// Set by the engine where the runtime has the time conversion.
	bool clock_enabled_ = false;
	PFN_xrVoidFunction to_clock_ = nullptr;
	/// The render thread's alone.
	xr::SubmitClock submit_;
};

} // namespace gubbins
