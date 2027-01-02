#include "core/figures/figure_need.h"

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/performance.hpp>

#include "core/headless.h"

namespace gubbins {

FigureNeed need_of(const Figure &figure) {
	if (figure.needs_render_time() || figure.source == FigureSource::RENDER_INFO) {
		return FigureNeed::PICTURE;
	}
	if (figure.source != FigureSource::MONITOR) {
		return FigureNeed::NOTHING;
	}
	switch (static_cast<godot::Performance::Monitor>(figure.monitor)) {
		case godot::Performance::RENDER_TOTAL_OBJECTS_IN_FRAME:
		case godot::Performance::RENDER_TOTAL_PRIMITIVES_IN_FRAME:
		case godot::Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME:
			return FigureNeed::PICTURE;
		case godot::Performance::RENDER_VIDEO_MEM_USED:
		case godot::Performance::RENDER_TEXTURE_MEM_USED:
		case godot::Performance::RENDER_BUFFER_MEM_USED:
		case godot::Performance::RENDER_STREAMING_TEXTURE_MEM_USED:
		case godot::Performance::PIPELINE_COMPILATIONS_CANVAS:
		case godot::Performance::PIPELINE_COMPILATIONS_MESH:
		case godot::Performance::PIPELINE_COMPILATIONS_SURFACE:
		case godot::Performance::PIPELINE_COMPILATIONS_DRAW:
		case godot::Performance::PIPELINE_COMPILATIONS_SPECIALIZATION:
			return FigureNeed::RENDERER;
		default:
			return FigureNeed::NOTHING;
	}
}

std::optional<Undrawn> undrawn_now() {
	if (is_headless()) {
		return Undrawn::NO_WINDOW;
	}
	return godot::DisplayServer::get_singleton()->window_can_draw() ? std::nullopt : std::optional(Undrawn::MINIMISED);
}

} // namespace gubbins
