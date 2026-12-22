#include "modules/gpu_passes/logic/pass_run.h"

#include <algorithm>
#include <limits>

namespace gubbins::gpu_passes {

namespace {

constexpr double NSEC_PER_MSEC = 1'000'000.0;

float msec_of(std::uint64_t nsec) {
	return static_cast<float>(static_cast<double>(nsec) / NSEC_PER_MSEC);
}

PassSample sample_of(const PassTime &time) {
	if (!time.seen) {
		return {};
	}
	const float own = time.own_known ? msec_of(time.own_nsec) : std::numeric_limits<float>::quiet_NaN();
	return time.known ? PassSample{ SampleState::KNOWN, msec_of(time.nsec), own } :
						PassSample{ SampleState::UNKNOWN, 0.0f, std::numeric_limits<float>::quiet_NaN() };
}

} // namespace

void PassRun::start(std::size_t frames, std::size_t warm_up) {
	*this = PassRun();
	wanted_ = frames;
	warm_up_left_ = warm_up;
	frame_stats_.reserve(frames);
	frame_ms_.reserve(frames);
}

bool PassRun::advance(std::uint64_t number) {
	if (full() || (last_number_.has_value() && number <= *last_number_)) {
		return false;
	}
	const std::uint64_t passed_over = last_number_.has_value() ? number - *last_number_ - 1 : 0;
	last_number_ = number;
	// A gap before the run's first frame lies in the warm-up.
	missed_ += rows_ > 0 ? passed_over : 0;
	return true;
}

bool PassRun::leave_out(std::uint64_t number) {
	return advance(number);
}

bool PassRun::add(const PassTable &table, std::uint64_t number, std::size_t marks) {
	if (!advance(number)) {
		return false;
	}
	if (warm_up_left_ > 0) {
		--warm_up_left_;
		return true;
	}
	most_marks_ = std::max(most_marks_, marks);
	renderer_rows_ += table.has_renderer_marks() ? 1 : 0;
	const std::optional<std::uint64_t> frame = table.frame_nsec();
	frame_ms_.push_back(frame.has_value() ? msec_of(*frame) : std::numeric_limits<float>::quiet_NaN());
	// Refuses a time that is not known.
	frame_stats_.add(frame_ms_.back());
	const std::vector<PassTime> &times = table.times();
	while (samples_.size() < times.size()) {
		samples_.push_back({ rows_, {} });
		samples_.back().samples.reserve(wanted_ - rows_);
	}
	for (std::size_t pass = 0; pass < samples_.size(); ++pass) {
		samples_[pass].samples.push_back(sample_of(times[pass]));
	}
	++rows_;
	return true;
}

PassSample PassRun::sample(PassId pass, std::size_t index) const {
	const Column &column = samples_[pass];
	return index < column.first ? PassSample{} : column.samples[index - column.first];
}

std::size_t PassRun::count(PassId pass, SampleState state) const {
	const Column &column = samples_[pass];
	const auto in_state = static_cast<std::size_t>(std::count_if(column.samples.begin(), column.samples.end(),
			[state](const PassSample &sample) { return sample.state == state; }));
	return in_state + (state == SampleState::ABSENT ? column.first : 0);
}

logic::RunStats PassRun::stats(PassId pass) const {
	logic::RunStats stats;
	stats.reserve(samples_[pass].samples.size());
	for (const PassSample &sample : samples_[pass].samples) {
		if (sample.state == SampleState::KNOWN) {
			stats.add(sample.ms);
		}
	}
	return stats;
}

std::optional<double> PassRun::share(PassId pass) const {
	if (!has_renderer_marks()) {
		return std::nullopt;
	}
	double taken = 0.0;
	double whole = 0.0;
	for (std::size_t index = 0; index < rows_; ++index) {
		const PassSample at = sample(pass, index);
		const float frame = frame_ms_[index];
		// A frame the pass did not run in counts: it took none of it.
		if (at.state != SampleState::UNKNOWN && frame > 0.0f) {
			taken += static_cast<double>(at.ms);
			whole += static_cast<double>(frame);
		}
	}
	return whole > 0.0 ? std::optional<double>(taken / whole) : std::nullopt;
}

} // namespace gubbins::gpu_passes
