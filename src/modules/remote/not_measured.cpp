#include "modules/remote/not_measured.h"

#include <optional>

#include "core/figures/figure_need.h"
#include "core/gubbins_host.h"

namespace gubbins::remote {

std::string why_not_drawn(std::span<const std::string> ids) {
	const std::optional<Undrawn> undrawn = undrawn_now();
	if (!undrawn.has_value()) {
		return {};
	}
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	std::string names;
	for (const std::string &id : ids) {
		const std::optional<Figure> figure = resolve_figure(id, *host.ptr());
		if (figure.has_value() && why_not_measured(need_of(*figure), undrawn).has_value()) {
			names += (names.empty() ? "`" : ", `") + id + "`";
		}
	}
	if (names.empty()) {
		return {};
	}
	return "\nNot measured: " + names + ", because the " + (undrawn == Undrawn::NO_WINDOW ? "game has no window" : "window of the game is minimised") + ". Start it with `in_front`.";
}

} // namespace gubbins::remote
