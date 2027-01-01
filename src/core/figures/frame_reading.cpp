#include "core/figures/frame_reading.h"

#include "core/figures/figure_band.h"
#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"

namespace gubbins {

logic::FrameReading read_frame(const GubbinsSampler &sampler, const GubbinsHost &host) {
	constexpr double SLOWEST_SHARE = 0.01;
	FigureContext context;
	context.sampler = &sampler;
	logic::FrameReading reading;
	reading.pace = read_pace(context, host);
	reading.times = { .mean_ms = reading.pace.mean_frame_ms, .slowest_ms = sampler.get_low(GubbinsSampler::PART_FRAME, SLOWEST_SHARE), .work_ms = sampler.get_mean(GubbinsSampler::PART_WORK), .scripts_ms = sampler.get_mean(GubbinsSampler::PART_PHYSICS) + sampler.get_mean(GubbinsSampler::PART_PROCESS) };
	reading.budget_ms = host.budget("frame_ms", host.tier_name());
	reading.state = logic::frame_state(reading.times, reading.pace, reading.budget_ms, host.warning_share());
	return reading;
}

} // namespace gubbins
