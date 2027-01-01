#include "modules/remote/top_canvas.h"

#include <cstdint>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/window.hpp>

namespace gubbins::remote {

namespace {

/// Above each layer that a game can give a CanvasLayer in the editor, and above the windows that the engine draws inside
/// another one.
constexpr std::int32_t LAYER = 1 << 20;

} // namespace

TopCanvas::TopCanvas(godot::Window &window) :
		window_(window.get_instance_id()), viewport_(window.get_viewport_rid()), canvas_(godot::RenderingServer::get_singleton()->canvas_create()) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->viewport_attach_canvas(viewport_, canvas_);
	server->viewport_set_canvas_stacking(viewport_, canvas_, LAYER, 0);
}

TopCanvas::~TopCanvas() {
	if (!canvas_.is_valid()) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	if (window() != nullptr) {
		server->viewport_remove_canvas(viewport_, canvas_);
	}
	server->free_rid(canvas_);
}

godot::Window *TopCanvas::window() const {
	return godot::Object::cast_to<godot::Window>(godot::ObjectDB::get_instance(window_));
}

} // namespace gubbins::remote
