#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gubbins::logic {

/// The parts of the main thread's work a host's own figure can be spent inside (`GubbinsRowSpec.frame_part`).
enum class FramePart : std::uint8_t {
	NONE, ///< Not inside one part: never a cause of "Bound by".
	PHYSICS,
	PROCESS,
	DRAW,
};

/// What holds the frame rate back, as "Bound by" says it.
enum class BoundCause : std::uint8_t {
	NONE, ///< Nothing measured yet.
	CAPPED, ///< The frame cap or the vertical sync.
	GPU, ///< The GPU's work.
	MEMORY, ///< The machine's memory, by the host's own pressure rule.
	VIDEO_MEMORY, ///< The card's memory, by the host's own pressure rule.
	PHYSICS, ///< The physics steps.
	PROCESS, ///< The process step: the game's logic.
	DRAW, ///< The draw on the main thread: the CPU's half of rendering.
	WAITING, ///< Neither the game's work nor the GPU: the machine's load or the display's pacing.
	HOST, ///< A host's own figure spent inside the largest part (`host_row` names it), such as a world streamer.
};

/// What `BoundBy::judge` weighs beyond the window's own figures: the frame the budget targets, the cap's interval and
/// the host's memory pressure.
struct BoundByLimits {
	/// The frame the budget targets, in milliseconds (NAN for none: then memory is never the cause).
	double target_frame_ms = 0.0;
	/// The shortest frame the game is held to, in milliseconds, or 0 when uncapped.
	double cap_ms = 0.0;
	/// How far the machine's memory and the card's are short, in bytes, by the host's own rule (0 for none).
	std::int64_t system_shortfall = 0;
	std::int64_t video_shortfall = 0;
};

/// Judges what holds the frame rate back, from the frame's parts over a window of `WINDOW_USEC`: the frame cap or the
/// vertical sync, the GPU, the host's memory pressure, one part of the main thread's work (or a host's own figure
/// inside it), or a wait outside the game.
///
/// Each sample's figures (the means of the frames since the last sample: the frame, its physics, process and draw; the
/// GPU's time of the view's last measured frame; each host row's value) are summed into running totals in place, so a
/// sample allocates nothing; the window's means are the totals over the count. The GPU's time and each host row are
/// counted apart: a sample that did not measure one (NAN) gives none.
///
/// Its rules (`judge`), first match wins. A frame within `CAP_TOLERANCE` of the cap's interval is the cap's, whatever
/// else is busy. A frame over its target while the host reports a memory shortfall is memory's (the machine's first,
/// then the card's). A GPU busy for `GPU_SHARE` of the frame is the limit. Work under `WORK_SHARE` of the frame is a
/// wait outside the game. Otherwise the largest part of the work is (physics, then draw, then process on a tie), or the
/// host row spent inside that part with the largest mean, where that mean is at least `HOST_SHARE` of the part's.
class BoundBy {
public:
	/// The span one judgement covers, in microseconds: long enough to read the text.
	static constexpr std::int64_t WINDOW_USEC = 2'500'000;
	/// The share of the frame the GPU's time must reach for the GPU to be the limit: where the bound unit's time equals
	/// the frame's (the convention of Unreal's `stat unit` and PIX), less the jitter of a mean of frames.
	static constexpr double GPU_SHARE = 0.85;
	/// How far over the cap's interval a mean frame may be and still be held by the cap: a held frame's mean reads a
	/// little over the interval, from the frames that missed it.
	static constexpr double CAP_TOLERANCE = 0.05;
	/// The share of the frame under which the main thread's work leaves it waiting on something outside the game.
	static constexpr double WORK_SHARE = 0.6;
	/// The share of a part a host row spent inside it must reach to be that part's cost.
	static constexpr double HOST_SHARE = 0.5;
	/// `host_row` when the cause is not a host row.
	static constexpr std::size_t NO_HOST_ROW = static_cast<std::size_t>(-1);

	/// Declares the host rows each sample gives a value for, in order, by the part each is spent inside; forgets the
	/// window. Sized here, once, so no sample allocates.
	void set_host_parts(std::span<const FramePart> parts);
	std::size_t host_row_count() const { return host_parts_.size(); }

	/// Adds one sample's figures, in milliseconds: the means of its frames and their parts, the GPU's time (NAN where no
	/// view is measured) and one value a host row (NAN where not measured; fewer values leave the rest unmeasured). The
	/// first sample after `restart` opens the window at `now_usec`.
	void add(std::int64_t now_usec, double frame_ms, double physics_ms, double process_ms, double draw_ms,
			double gpu_ms, std::span<const double> host_ms = {});

	/// Whether `WINDOW_USEC` has passed at `now_usec` since the window opened.
	bool is_due(std::int64_t now_usec) const { return opened_usec_ >= 0 && now_usec - opened_usec_ >= WINDOW_USEC; }

	/// Forgets every sample and closes the window; the next `add` opens the next.
	void restart();

	/// What holds the frame rate back over the window against `limits`; a host row cause is named by `host_row`.
	BoundCause judge(const BoundByLimits &limits);

	/// The host row the last `judge` named (`NO_HOST_ROW` unless it answered HOST).
	std::size_t host_row() const { return host_row_; }

	/// How many samples the window holds.
	std::int64_t samples() const { return samples_; }
	/// The window's mean frame and parts, in milliseconds (0 before the first sample).
	double frame_ms() const { return mean(frame_sum_, samples_); }
	double physics_ms() const { return mean(physics_sum_, samples_); }
	double process_ms() const { return mean(process_sum_, samples_); }
	double draw_ms() const { return mean(draw_sum_, samples_); }
	/// The window's mean GPU time over the samples that measured one (0 before the first).
	double gpu_ms() const { return mean(gpu_sum_, gpu_samples_); }
	/// The window's mean of host row `row` over the samples that measured it (0 before the first, or for no such row).
	double host_ms(std::size_t row) const;

private:
	static double mean(double sum, std::int64_t count) { return count > 0 ? sum / static_cast<double>(count) : 0.0; }
	/// The mean of the part `part` names.
	double part_ms(FramePart part) const;

	struct HostTotal {
		double sum = 0.0;
		std::int64_t samples = 0;
	};

	double frame_sum_ = 0.0;
	double physics_sum_ = 0.0;
	double process_sum_ = 0.0;
	double draw_sum_ = 0.0;
	double gpu_sum_ = 0.0;
	std::int64_t samples_ = 0;
	std::int64_t gpu_samples_ = 0;
	std::int64_t opened_usec_ = -1;
	std::vector<FramePart> host_parts_;
	std::vector<HostTotal> host_totals_;
	std::size_t host_row_ = NO_HOST_ROW;
};

} // namespace gubbins::logic
