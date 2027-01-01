#include "core/figures/figure_band.h"

#include <algorithm>
#include <limits>

#include "core/gubbins_host.h"
#include "core/logic/frame_state.h"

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

void time_frames(logic::Pace &pace, const FigureContext &reading) {
	const logic::RollingStats *frames =
			reading.sampler != nullptr ? &reading.sampler->rolling(GubbinsSampler::PART_FRAME) : nullptr;
	const bool timed = frames != nullptr && frames->count() > 0;
	pace.mean_frame_ms = timed ? frames->mean() : std::numeric_limits<double>::quiet_NaN();
	pace.slowest_ms = timed ? frames->low(logic::SLOWEST_SHARE) : std::numeric_limits<double>::quiet_NaN();
}

logic::Pace read_pace(const FigureContext &reading, const GubbinsHost &host) {
	logic::Pace pace{ .cap_ms = host.frame_cap_ms(), .waits_in_draw = host.waits_in_draw() };
	time_frames(pace, reading);
	return pace;
}

logic::Band figure_band(const Figure &figure, double value, double budget, double warning_share, const logic::Pace &pace,
		const FigureContext &reading) {
	if (figure.is_frame_time()) {
		const bool rate = figure.source == FigureSource::FRAMES_PER_SECOND;
		if (!rate) {
			return logic::band_of_frame(value, budget, warning_share, pace);
		}
		if (pace.may_be_wait(pace.mean_frame_ms)) {
			return logic::Band::NONE;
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
