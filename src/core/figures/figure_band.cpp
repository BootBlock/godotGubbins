#include "core/figures/figure_band.h"

#include <limits>

#include "core/gubbins_host.h"

namespace gubbins {

double mean_frame_ms(const FigureContext &reading) {
	const logic::RollingStats *frames =
			reading.sampler != nullptr ? &reading.sampler->rolling(GubbinsSampler::PART_FRAME) : nullptr;
	return frames != nullptr && frames->count() > 0 ? frames->mean() : std::numeric_limits<double>::quiet_NaN();
}

logic::Pace read_pace(const FigureContext &reading, const GubbinsHost &host) {
	return {
		.mean_frame_ms = mean_frame_ms(reading),
		.cap_ms = host.frame_cap_ms(),
		.waits_in_draw = host.waits_in_draw(),
	};
}

logic::Band figure_band(const Figure &figure, double value, double budget, double warning_share, const logic::Pace &pace,
		const FigureContext &reading) {
	if (figure.is_frame_time()) {
		const bool rate = figure.source == FigureSource::FRAMES_PER_SECOND;
		if (pace.may_be_wait(rate ? pace.mean_frame_ms : value)) {
			return logic::Band::NONE;
		}
		if (pace.held()) {
			Figure work = figure;
			work.part = GubbinsSampler::PART_WORK;
			return logic::band_of(read_figure(work, reading), budget, warning_share, true);
		}
	}
	const bool holds_wait = pace.waits_in_draw && figure.source == FigureSource::SAMPLER &&
			(figure.part == GubbinsSampler::PART_DRAW || figure.part == GubbinsSampler::PART_WORK);
	if (holds_wait && pace.may_be_wait(value)) {
		return logic::Band::NONE;
	}
	return logic::band_of(value, budget, warning_share, figure.higher_is_worse);
}

} // namespace gubbins
