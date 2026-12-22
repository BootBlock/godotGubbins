#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/logic/frame_split.h"
#include "core/logic/frame_totals.h"
#include "core/logic/measured_frame.h"
#include "core/logic/part_figures.h"

namespace gubbins::logic {

/// The parts of a frame that figures are kept for: the whole frame, its three steps, and the steps together.
enum class SampledPart : std::uint8_t { FRAME, PHYSICS, PROCESS, DRAW, WORK, COUNT };

/// The figure of `part` in `frame` (a frame's parts, or their means over a span), in milliseconds.
double part_of(const FrameParts &frame, SampledPart part);

/// The frames the sampler times, from its marks: the last one, each part's history and rolling window, and the running
/// totals. A frame drawn while a headset is not in use (`headset_unused`) is timed, numbered and kept in the histories,
/// and left out of the windows and the totals.
class SampledFrames {
public:
	/// The samples each part's history keeps for a graph, and the frames each rolling window spans.
	static constexpr std::int64_t HISTORY_FRAMES = 600;
	static constexpr std::int64_t WINDOW_FRAMES = 1200;

	/// Takes one mark at `usec`. Returns whether it closed a frame, which is then the last one.
	bool mark(FrameSplit::Mark kind, std::int64_t usec);
	/// Forgets the frame in flight.
	void reset_split() { split_.reset(); }
	/// Forgets every part's history and window. The totals and the frame's number go on.
	void clear();

	const FrameParts &last() const { return split_.last(); }
	const FrameMarks &last_marks() const { return split_.last_marks(); }
	/// Whether the last frame is a measure of the game.
	bool last_measured() const { return last_measured_; }
	/// The number of the last frame, from 1, never cleared.
	std::int64_t number() const { return number_; }
	const PartFigures &figures(SampledPart part) const { return parts_[static_cast<std::size_t>(part)]; }
	/// The totals of the measured frames, never cleared.
	const FrameTotals &totals() const { return totals_; }

private:
	/// A part's figures at the sizes above.
	struct Figures : PartFigures {
		Figures() :
				PartFigures(static_cast<std::size_t>(HISTORY_FRAMES), static_cast<std::size_t>(WINDOW_FRAMES)) {}
	};

	FrameSplit split_;
	FrameTotals totals_;
	std::array<Figures, static_cast<std::size_t>(SampledPart::COUNT)> parts_;
	MeasuredFrame measured_;
	bool last_measured_ = true;
	std::int64_t number_ = 0;
};

} // namespace gubbins::logic
