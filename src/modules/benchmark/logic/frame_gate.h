#pragma once

#include <cstdint>

#include "core/logic/unused_limit.h"

namespace gubbins::benchmark {

/// Says what each frame drawn during a run is to the run: one of its warm-up, one it measures, or one it leaves out
/// because it was drawn while a headset is not in use. It also tells the cost scopes' spans that a measured frame dropped
/// from those that any other frame did, which cost the run nothing.
class FrameGate {
public:
	enum class Frame : std::uint8_t {
		LEFT_OUT, ///< No measure of the game: it counts neither for the run nor for its warm-up.
		GIVE_UP, ///< Left out, and the headset was unused for the whole time a run waits for it.
		WARM_UP,
		MEASURED,
	};

	/// Starts a run after `warm_up` frames, with `dropped` spans dropped before it.
	explicit FrameGate(std::int64_t warm_up = 0, std::uint64_t dropped = 0) : warm_up_left_(warm_up), dropped_(dropped) {}

	/// Takes the frame that closed at `usec`, `measured` or drawn while the headset is not in use, with `dropped` spans
	/// dropped in all so far.
	Frame take(bool measured, std::int64_t usec, std::uint64_t dropped) {
		const bool lost_spans = dropped > dropped_;
		dropped_ = dropped;
		if (unused_.reached(measured, usec)) {
			return Frame::GIVE_UP;
		}
		if (!measured) {
			return Frame::LEFT_OUT;
		}
		if (warm_up_left_ > 0) {
			--warm_up_left_;
			return Frame::WARM_UP;
		}
		spans_lost_ = spans_lost_ || lost_spans;
		return Frame::MEASURED;
	}

	bool warming_up() const { return warm_up_left_ > 0; }
	/// Whether a measured frame dropped a span.
	bool spans_lost() const { return spans_lost_; }

private:
	std::int64_t warm_up_left_ = 0;
	std::uint64_t dropped_ = 0;
	bool spans_lost_ = false;
	logic::UnusedLimit unused_;
};

} // namespace gubbins::benchmark
