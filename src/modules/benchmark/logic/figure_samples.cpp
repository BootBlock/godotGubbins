#include "modules/benchmark/logic/figure_samples.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "core/logic/run_stats.h"
#include "modules/benchmark/logic/judgement.h"

namespace gubbins::benchmark {

namespace {

/// The mean of the highest `share` of `ordered` (smallest first, not empty), at least one, the count rounded up.
double mean_of_highest(const std::vector<float> &ordered, double share) {
	const auto wanted = static_cast<std::size_t>(std::ceil(static_cast<double>(ordered.size()) * share));
	const std::size_t take = std::clamp<std::size_t>(wanted, 1, ordered.size());
	return std::accumulate(ordered.end() - static_cast<std::ptrdiff_t>(take), ordered.end(), 0.0) /
			static_cast<double>(take);
}

} // namespace

std::array<double, RUN_STATISTICS> statistics_of(const std::vector<float> &samples) {
	logic::RunStats run;
	run.reserve(samples.size());
	for (const float sample : samples) {
		run.add(sample);
	}
	if (run.count() == 0) {
		return {};
	}
	const std::vector<float> &ordered = run.ordered();
	return { run.mean(), run.percentile(0.50), run.percentile(0.95), run.percentile(0.99), run.worst(),
		mean_of_highest(ordered, 0.01), mean_of_highest(ordered, 0.001) };
}

FigureSamples &SampleTable::figure(const std::string &id, std::string_view unit) {
	const auto [at, made] = figures_.try_emplace(id);
	if (made) {
		at->second.unit = unit;
		at->second.samples.reserve(frames_);
	}
	return at->second;
}

void SampleTable::write(FigureSamples &figure, float value) {
	if (full()) {
		return;
	}
	// The frames it was not met in are 0; a second value in one frame takes the first's place.
	figure.samples.resize(closed_ + 1, 0.0f);
	figure.samples[closed_] = value;
}

void SampleTable::finish(std::string_view short_reason) {
	for (auto &[id, figure] : figures_) {
		if (figure.per_frame) {
			figure.samples.resize(closed_, 0.0f);
		}
		if (!figure.reason.empty()) {
			continue;
		}
		if (figure.per_frame && closed_ < frames_) {
			figure.reason = short_reason;
		} else if (figure.samples.empty()) {
			figure.reason = REASON_NOT_MEASURED;
		} else if (std::any_of(figure.samples.begin(), figure.samples.end(), [](float ms) { return std::isnan(ms); })) {
			figure.reason = REASON_SAMPLES_UNKNOWN;
		}
	}
}

} // namespace gubbins::benchmark
