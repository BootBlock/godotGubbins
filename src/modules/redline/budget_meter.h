#pragma once

#include <cstddef>

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include "modules/redline/bar_layer.h"

namespace gubbins {

/// The small bar beside a figure that has a budget. A value inside its budget fills its share of the bar. A value past
/// it fills the whole bar, and a mark shows where the budget ends, so the bar says how far past it the value is.
class BudgetMeter {
public:
	/// How a meter is worn now.
	struct Wear {
		godot::Color track;
		godot::Color fill;
		godot::Color mark;
		float scale;
	};

	/// Makes its bars in `bars`, which outlives it.
	void create(BarLayer &bars);
	bool exists() const { return bars_ != nullptr; }
	/// Shows `value` (NAN for none) against `budget` in `rect`. `over` marks the budget inside the bar.
	void show(const godot::Rect2 &rect, double value, double budget, bool over, const Wear &wear);
	void hide();

private:
	/// The track, the value as far as its budget, what passes the budget, and the budget's mark, each over the last.
	enum Bar : std::size_t { TRACK, WITHIN, PAST, MARK, BARS };
	void set(Bar bar, const godot::Rect2 &rect, const godot::Color &colour) { bars_->set(first_ + bar, rect, colour); }

	BarLayer *bars_ = nullptr;
	std::size_t first_ = 0;
};

} // namespace gubbins
