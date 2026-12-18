#include "modules/capture/hitch_figures.h"

#include <limits>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/capture/gubbins_hitch_recorder.h"

namespace gubbins::capture {

std::optional<Figure> HitchFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	if (id != ROOT) {
		return std::nullopt;
	}
	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.unit = logic::ValueUnit::COUNT;
	figure.precision = 0;
	figure.interval_usec = COUNT_INTERVAL_USEC;
	figure.label = host.translate("Hitches (last minute)");
	figure.tooltip = host.translate(
			"The hitches recorded in the last 60 seconds: frames far slower than the median frame "
			"(gubbins/capture/hitch_factor and hitch_min_ms). Recorded while a Redline panel or overlay is open.");
	return figure;
}

void HitchFamily::list_ids(godot::PackedStringArray &ids) const {
	ids.push_back(string_of(ROOT));
}

std::unique_ptr<FigureFeed> HitchFamily::make_feed(const GubbinsHost & /*host*/) const {
	return std::make_unique<HitchFeed>(*this);
}

const HitchFamily &hitch_family() {
	static const HitchFamily family;
	return family;
}

double HitchFeed::value(const Figure & /*figure*/) const {
	return GubbinsHitchRecorder::get_shared()->recent_hitches();
}

double HitchFeed::text_band_value(const Figure & /*figure*/) const {
	return std::numeric_limits<double>::quiet_NaN();
}

} // namespace gubbins::capture
