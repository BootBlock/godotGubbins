#pragma once

#include <cstdint>
#include <optional>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "modules/remote/logic/experiment_texts.h"

namespace gubbins::remote {

/// What the other programs put on the graphics card during a measurement, from the figure `counter.gpu_load_others`.
/// It holds the counter only from `begin` to `end`. The counter gives a value each second, the first after one to two.
class OtherLoad {
public:
	void begin();
	/// Once in each frame. A value counts for the time since the last frame.
	void sample();
	/// Whether the first value is there, or none will come: a measurement that begins then has a value from the second
	/// before it on, however short it is.
	bool is_ready() const;
	/// Lets go of the counter. Answers the load of the time that had one, or nothing where there was none.
	std::optional<CardLoad> end();

private:
	FigureHold hold_;
	/// Empty where the module Counters does not run.
	std::optional<Figure> figure_;
	/// Percent times microseconds, and the microseconds.
	double sum_ = 0.0;
	double time_usec_ = 0.0;
	double most_ = 0.0;
	std::int64_t begun_usec_ = 0;
	std::int64_t last_usec_ = 0;
};

} // namespace gubbins::remote
