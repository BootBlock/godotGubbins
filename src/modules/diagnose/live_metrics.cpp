#include "modules/diagnose/live_metrics.h"

#include <memory>

#include "core/figures/figure_family.h"
#include "core/text.h"
#include "modules/diagnose/bound_by_feed.h"

namespace gubbins {

godot::String LiveMetrics::verdict() const {
	const FigureFeed *feed = feed_of(figures_.probes_held().feeds(), &bound_by_family());
	if (feed == nullptr) {
		return godot::String();
	}
	Figure figure;
	figure.kind = FigureKind::TEXT;
	// The feed's band value is NAN until its first judgement: "Measuring" is no verdict.
	const double judged = feed->text_band_value(figure);
	return judged == judged ? feed->text(figure) : godot::String();
}

godot::PackedStringArray LiveMetrics::places(const godot::PackedStringArray &ids) const {
	godot::PackedStringArray places;
	std::vector<const Figure *> named;
	for (const std::unique_ptr<FigureFeed> &feed : figures_.probes_held().feeds()) {
		named.clear();
		for (std::uint32_t slot = 0; slot < figures_.size(); ++slot) {
			if (figures_.figure(slot).family == &feed->family() && ids.has(string_of(figures_.id(slot)))) {
				named.push_back(&figures_.figure(slot));
			}
		}
		if (!named.empty()) {
			feed->add_places(named, places, figures_.host());
		}
	}
	return places;
}

void LiveMetrics::hold(bool held) {
	if (!held) {
		figures_.release();
	} else if (!figures_.holding()) {
		figures_.hold();
	}
}

} // namespace gubbins
