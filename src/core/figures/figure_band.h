#pragma once

#include "core/figures/figure_catalogue.h"
#include "core/logic/bands.h"
#include "core/logic/pace.h"

namespace gubbins {

class GubbinsHost;

/// The pace the game is held to now, by `host`'s cap and the frames `reading` has timed.
logic::Pace read_pace(const FigureContext &reading, const GubbinsHost &host);

/// How `value`, the value of `figure` now, stands against `budget`. A time of the frame that a cap can explain has no
/// band, because the wait is no cost of the game. Of a work that can hold the wait, only the physics and the process step count. Every other value is judged as it is.
logic::Band figure_band(const Figure &figure, double value, double budget, double warning_share, const logic::Pace &pace,
		const FigureContext &reading);

} // namespace gubbins
