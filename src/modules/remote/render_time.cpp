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
	return "\nNot measured: " + names + ". " +
			(HeadlessView::size().has_value() ? "The game has no window, so it draws nothing. Start it without `headless` and with `in_front`."
											  : "The engine measures no render time while the window of the game is minimised. Start the game with `in_front`.");
}

} // namespace gubbins::remote
