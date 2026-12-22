#include "modules/gpu_passes/logic/pass_window.h"

#include <algorithm>

#include "core/logic/run_stats.h"

namespace gubbins::gpu_passes {

namespace {

constexpr double NSEC_PER_MSEC = 1'000'000.0;

} // namespace

PassWindow::PassWindow(std::size_t capacity) :
		capacity_(std::max<std::size_t>(capacity, 1)), frame_nsec_(capacity_, UNKNOWN) {}

void PassWindow::add(const PassTable &table) {
	const bool full = frames_ == capacity_;
	if (full) {
		for (Column &column : columns_) {
			count(column, next_, false);
		}
		frame_sum_ -= frame_nsec_[next_] < UNKNOWN ? frame_nsec_[next_] : 0;
	}
	while (columns_.size() < table.passes().size()) {
		// The frames before a pass was met did not run it, and count against its share as such.
		Column &column = columns_.emplace_back();
		column.nsec.assign(capacity_, ABSENT);
		column.shared_frames = frame_sum_;
	}

	const std::optional<std::uint64_t> frame = table.has_renderer_marks() ? table.frame_nsec() : std::nullopt;
	const auto kept = [](std::uint64_t nsec) { return static_cast<std::uint32_t>(std::min(nsec, LONGEST_NSEC)); };
	frame_nsec_[next_] = frame.has_value() ? kept(*frame) : UNKNOWN;
	frame_sum_ += frame.has_value() ? frame_nsec_[next_] : 0;
	for (PassId pass = 0; pass < columns_.size(); ++pass) {
		const PassTime &time = table.times()[pass];
		columns_[pass].nsec[next_] = time.known ? kept(time.nsec) : time.seen ? UNKNOWN : ABSENT;
		count(columns_[pass], next_, true);
	}
	next_ = (next_ + 1) % capacity_;
	frames_ += full ? 0 : 1;
}

void PassWindow::count(Column &column, std::size_t at, bool in) {
	const std::uint32_t nsec = column.nsec[at];
	const std::uint32_t frame = frame_nsec_[at];
	const auto tally = [in](auto &sum, auto by) { sum = in ? sum + by : sum - by; };
	if (nsec != UNKNOWN && frame != UNKNOWN) {
		tally(column.shared_frames, std::uint64_t{ frame });
		tally(column.shared_sum, std::uint64_t{ nsec == ABSENT ? 0 : nsec });
	}
	if (nsec == ABSENT) {
		return;
	}
	tally(column.ran, std::size_t{ 1 });
	if (nsec == UNKNOWN) {
		return;
	}
	tally(column.known, std::size_t{ 1 });
	tally(column.sum, std::uint64_t{ nsec });
	if (in) {
		column.times.add(nsec);
	} else {
		column.times.remove(nsec);
	}
}

void PassWindow::clear() {
	next_ = 0;
	frames_ = 0;
	frame_sum_ = 0;
	std::fill(frame_nsec_.begin(), frame_nsec_.end(), UNKNOWN);
	columns_.clear();
}

std::optional<double> PassWindow::mean_ms(PassId pass) const {
	if (known(pass) == 0) {
		return std::nullopt;
	}
	return static_cast<double>(columns_[pass].sum) / static_cast<double>(columns_[pass].known) / NSEC_PER_MSEC;
}

std::optional<double> PassWindow::total_ms(PassId pass) const {
	if (known(pass) == 0) {
		return std::nullopt;
	}
	return static_cast<double>(columns_[pass].sum) / NSEC_PER_MSEC;
}

std::optional<double> PassWindow::percentile_ms(PassId pass, double share) const {
	if (known(pass) == 0) {
		return std::nullopt;
	}
	const Column &column = columns_[pass];
	return column.times.at_rank(logic::RunStats::rank_of(column.known, share)) / NSEC_PER_MSEC;
}

std::optional<double> PassWindow::worst_ms(PassId pass) const {
	if (known(pass) == 0) {
		return std::nullopt;
	}
	std::uint32_t worst = 0;
	for (const std::uint32_t nsec : columns_[pass].nsec) {
		worst = nsec < UNKNOWN ? std::max(worst, nsec) : worst;
	}
	return worst / NSEC_PER_MSEC;
}

std::optional<double> PassWindow::share_percent(PassId pass) const {
	if (known(pass) == 0 || columns_[pass].shared_frames == 0) {
		return std::nullopt;
	}
	return 100.0 * static_cast<double>(columns_[pass].shared_sum) / static_cast<double>(columns_[pass].shared_frames);
}

} // namespace gubbins::gpu_passes
