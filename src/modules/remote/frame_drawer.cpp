#include "modules/remote/frame_drawer.h"

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>

namespace gubbins::remote {

void FrameDrawer::begin() {
	godot::Engine *engine = godot::Engine::get_singleton();
	last_drawn_ = engine->get_frames_drawn();
	last_frame_ = static_cast<std::int64_t>(engine->get_process_frames());
}

std::int64_t FrameDrawer::draw_if_nobody_did() {
	godot::Engine *engine = godot::Engine::get_singleton();
	const auto frame = static_cast<std::int64_t>(engine->get_process_frames());
	const std::int64_t drawn = engine->get_frames_drawn() - last_drawn_;
	// The engine draws a frame at its end, and its number goes up after that.
	std::int64_t drawn_frame = frame - 1;
	// Where the engine left out one of the frames, the last drawn one may be any of them. So this draws one too, and its
	// number is always known. A frame of a minimised window counts as drawn, but the engine leaves the window out of it.
	if (drawn <= 0 || drawn < frame - last_frame_ || !godot::DisplayServer::get_singleton()->window_can_draw()) {
		godot::RenderingServer::get_singleton()->force_draw(false);
		drawn_frame = frame;
	}
	last_drawn_ = engine->get_frames_drawn();
	last_frame_ = frame;
	return drawn_frame;
}

} // namespace gubbins::remote
