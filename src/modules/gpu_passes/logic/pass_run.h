#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/logic/run_stats.h"
#include "modules/gpu_passes/logic/pass_table.h"

namespace gubbins::gpu_passes {

/// What a frame of a run holds of a pass.
enum class SampleState : std::uint8_t {
	/// No mark of the frame named the pass: it did not run.
	ABSENT,
	/// It ran, and its time could not be told.
	UNKNOWN,
	KNOWN,
};

/// A pass in one frame of a run, in milliseconds (0 unless known).
struct PassSample {
	SampleState state = SampleState::ABSENT;
	float ms = 0.0f;
	/// The time outside every pair of marks, NAN where it is unknown.
	float own_ms = 0.0f;
};

/// A bounded run of frames: every sample of every pass, the first `warm_up` frames left out. The device gives a frame's
/// marks some frames late and may give the same ones twice, so each frame counts once, by its number, and a number
/// passed over counts as missed.
class PassRun {
public:
	/// Forgets the last run and starts one of `frames` frames after `warm_up`.
	void start(std::size_t frames, std::size_t warm_up);
	/// Adds what `table` says of the frame `number`; false once the run is full, or for a frame it has met.
	bool add(const PassTable &table, std::uint64_t number, std::size_t marks);
	/// Leaves out the frame `number`, which is no measure of the game: it counts neither for the run, nor for its
	/// warm-up, nor as missed. False as for `add`.
	bool leave_out(std::uint64_t number);

	bool full() const { return rows_ == wanted_; }
	/// The frames held.
	std::size_t frames() const { return rows_; }
	std::size_t wanted() const { return wanted_; }
	/// The frames passed over since the warm-up ended.
	std::uint64_t missed() const { return missed_; }
	/// The most marks one frame held, to set against the device's limit.
	std::size_t most_marks() const { return most_marks_; }
	/// Whether every frame held the renderer's own marks.
	bool has_renderer_marks() const { return rows_ > 0 && renderer_rows_ == rows_; }

	/// The passes the run met: ids below this (one of them that no frame held has only absent samples).
	std::size_t passes() const { return samples_.size(); }
	/// The pass's sample in the frame at `index` of the run.
	PassSample sample(PassId pass, std::size_t index) const;
	/// How many of its samples are in `state`.
	std::size_t count(PassId pass, SampleState state) const;
	/// The pass's known times in order, for its statistics.
	logic::RunStats stats(PassId pass) const;
	/// The known times of the frames, each from its first mark to its last, in milliseconds, for their statistics.
	const logic::RunStats &frame_stats() const { return frame_stats_; }
	/// Each frame's own, NAN where it is unknown.
	const std::vector<float> &frame_samples() const { return frame_ms_; }
	/// The pass's time as a share of the frames' (0 to 1), over the frames that know both; nothing without the
	/// renderer's marks in every frame, since the marks then do not span the frame.
	std::optional<double> share(PassId pass) const;

private:
	/// Moves on to the frame `number` and counts those passed over; false as for `add`.
	bool advance(std::uint64_t number);

	std::size_t wanted_ = 0;
	std::size_t warm_up_left_ = 0;
	std::size_t rows_ = 0;
	std::size_t renderer_rows_ = 0;
	std::size_t most_marks_ = 0;
	std::uint64_t missed_ = 0;
	std::optional<std::uint64_t> last_number_;
	/// Each pass's samples from the run's first frame; a pass met later starts at the frame that met it.
	struct Column {
		std::size_t first = 0;
		std::vector<PassSample> samples;
	};
	std::vector<Column> samples_;
	logic::RunStats frame_stats_;
	std::vector<float> frame_ms_;
};

} // namespace gubbins::gpu_passes
