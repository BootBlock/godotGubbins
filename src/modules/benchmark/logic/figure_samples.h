#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "modules/benchmark/logic/judgement.h"

namespace gubbins::benchmark {

/// The statistics of a figure over the frames of one run, in the order a report writes them.
enum class RunStatistic : std::uint8_t {
	MEAN,
	MEDIAN,
	P95,
	P99,
	WORST,
	LOW_1, ///< The mean of the highest 1 % of the frames (at least one): the time behind the "1 % low".
	LOW_01, ///< The same of the highest 0.1 %.
};
inline constexpr std::size_t RUN_STATISTICS = 7;

/// Each statistic's name in a report.
inline constexpr std::array<std::string_view, RUN_STATISTICS> RUN_STATISTIC_NAMES{ "mean", "median", "p95", "p99",
	"worst", "low_1", "low_01" };

/// What `samples` come to, a value a statistic; every one 0 with no samples. The ranks are `logic::RunStats`'.
std::array<double, RUN_STATISTICS> statistics_of(const std::vector<float> &samples);

/// One figure's samples in a run: a value a frame, NAN where it was not known.
struct FigureSamples {
	/// How the value is written: "ms", "bytes", "percent" or "count".
	std::string_view unit = "ms";
	/// Whether a higher value is a loss, as with a time. For a frame rate or a score it is a gain.
	bool higher_is_worse = true;
	std::vector<float> samples;
	/// Whether the samples are a count or a host's own set rather than one a frame, so their number is not checked.
	bool per_frame = true;
	/// Why it has no result, or empty.
	std::string reason;
};

/// The samples of one run by figure id, frame by frame: a figure first met in a later frame (a cost scope that had not
/// run) has 0 for the frames before it, and one that a frame does not have has 0 for that frame.
class SampleTable {
public:
	/// Starts a run of `frames` frames, forgetting the last.
	explicit SampleTable(std::size_t frames = 0) : frames_(frames) {}

	/// The figure `id`, made where it is new, with room for every frame. It stays where it is.
	FigureSamples &figure(const std::string &id, std::string_view unit);
	/// Writes the value of `figure` in the frame open now.
	void write(FigureSamples &figure, float value);
	/// Closes the frame.
	void close_frame() { ++closed_; }

	std::size_t wanted() const { return frames_; }
	std::size_t closed() const { return closed_; }
	bool full() const { return closed_ >= frames_; }

	/// Fills each figure of a frame to the frames closed, and gives each that lacks frames or has an unknown sample its
	/// reason. Called once, as the run ends.
	void finish(std::string_view short_reason = REASON_FRAMES_MISSING);

	/// Every figure, by id.
	const std::map<std::string, FigureSamples, std::less<>> &figures() const { return figures_; }

private:
	std::size_t frames_ = 0;
	std::size_t closed_ = 0;
	std::map<std::string, FigureSamples, std::less<>> figures_;
};

} // namespace gubbins::benchmark
