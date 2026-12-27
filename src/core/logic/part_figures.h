#pragma once

#include <cstddef>

#include "core/logic/fixed_ring.h"
#include "core/logic/rolling_stats.h"

namespace gubbins::logic {

/// One part of the frame as the sampler keeps it: a history for a graph, and a rolling window for its figures.
struct PartFigures {
	PartFigures(std::size_t history_frames, std::size_t window_frames) :
			history(history_frames), rolling(window_frames) {}

	/// Adds a frame's `ms`. A frame that is not `measured` (the headset is not in use, so it says nothing about the game)
	/// stays on the graph and is left out of the figures.
	void push(float ms, bool measured) {
		history.push(ms);
		if (measured) {
			rolling.push(ms);
		}
	}

	void clear() {
		history.clear();
		rolling.clear();
	}

	FixedRing history;
	RollingStats rolling;
};

} // namespace gubbins::logic
