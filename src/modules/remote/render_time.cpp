#include "modules/remote/render_time.h"

#include <optional>

#include <godot_cpp/classes/display_server.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "modules/remote/headless_view.h"

namespace gubbins::remote {

std::string why_no_render_time(std::span<const std::string> ids) {
	if (godot::DisplayServer::get_singleton()->window_can_draw()) {
		return {};
	}
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	std::string names;
	for (const std::string &id : ids) {
		const std::optional<Figure> figure = resolve_figure(id, *host.ptr());
		if (figure.has_value() && (figure->source == FigureSource::RENDER_GPU || figure->source == FigureSource::RENDER_CPU)) {
			names += (names.empty() ? "`" : ", `") + id + "`";
		}
	}
	if (names.empty()) {
		return {};
	}
	return "\nNot measured: " + names + ", because the " + (HeadlessView::size().has_value() ? "game has no window" : "window of the game is minimised") + ". Start it with `in_front`.";
}

} // namespace gubbins::remote
