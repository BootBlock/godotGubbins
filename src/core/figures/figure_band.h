#pragma once

#include "core/figures/figure_catalogue.h"
#include "core/logic/bands.h"
#include "core/logic/pace.h"

namespace gubbins {

class GubbinsHost;

/// The mean frame that `reading` has timed, in milliseconds, or NAN before the first.
double mean_frame_ms(const FigureContext &reading);

/// The pace the game is held to now, by `host`'s cap and the frames `reading` has timed. It asks the system for the
/// screen, so a reader keeps it and asks again at a slow rate.
logic::Pace read_pace(const FigureContext &reading, const GubbinsHost &host);

/// How `value`, the value of `figure` now, stands against `budget`. A time of the frame that a cap can explain has no
/// band, because the wait is no cost of the game. A longer time in a held game is judged by the work in it, against the
/// same budget. Of a work that can hold the wait, only the physics and the process step count. Every other value is judged as it is.
logic::Band figure_band(const Figure &figure, double value, double budget, double warning_share, const logic::Pace &pace,
		const FigureContext &reading);

} // namespace gubbins
