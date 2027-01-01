#include "core/figures/figure_band.h"

#include <algorithm>
#include <limits>

#include "core/gubbins_host.h"

namespace gubbins {

namespace {

double read_part(GubbinsSampler::Part part, Statistic statistic, const FigureContext &reading) {
	Figure figure;
	figure.source = FigureSource::SAMPLER;
	figure.part = part;
	figure.statistic = statistic;
	return read_figure(figure, reading);
}

/// The physics and the process step by `statistic`. The slowest of each may be in two frames, so there the longer one alone
/// is certain.
double read_scripts(Statistic statistic, const FigureContext &reading) {
	const double physics = read_part(GubbinsSampler::PART_PHYSICS, statistic, reading);
	const double process = read_part(GubbinsSampler::PART_PROCESS, statistic, reading);
	return statistic == Statistic::MEAN || statistic == Statistic::LAST ? physics + process : std::max(physics, process);
}

} // namespace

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
			return logic::band_of_work(read_part(GubbinsSampler::PART_WORK, figure.statistic, reading),
					read_scripts(figure.statistic, reading), budget, warning_share, pace);
		}
	} else if (figure.source == FigureSource::SAMPLER && pace.may_hide_wait(value)) {
		if (figure.part == GubbinsSampler::PART_WORK) {
			return logic::band_of_work(value, read_scripts(figure.statistic, reading), budget, warning_share, pace);
		}
		if (figure.part == GubbinsSampler::PART_DRAW) {
			return logic::Band::NONE;
		}
	}
	return logic::band_of(value, budget, warning_share, figure.higher_is_worse);
}

} // namespace gubbins
