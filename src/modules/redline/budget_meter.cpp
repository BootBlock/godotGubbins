#include "modules/redline/budget_meter.h"

#include <algorithm>
#include <cmath>

namespace gubbins {

namespace {

/// The mark of the budget: its width, and how far it passes the bar at each end.
constexpr float MARK_WIDTH = 2.0f;
constexpr float MARK_REACH = 3.0f;
/// How strong the part of a value inside its budget is where the value passes it, so the part past it leads.
constexpr float WITHIN_ALPHA = 0.45f;

} // namespace

void BudgetMeter::create(BarLayer &bars) {
	bars_ = &bars;
	first_ = bars.add();
	for (std::size_t bar = TRACK + 1; bar < BARS; ++bar) {
		bars.add();
	}
}

void BudgetMeter::show(const godot::Rect2 &rect, double value, double budget, bool over, const Wear &wear) {
	set(TRACK, rect, wear.track);
	const double whole = over ? value : budget;
	const double inside = std::isfinite(value) ? std::clamp(std::min(value, budget) / whole, 0.0, 1.0) : 0.0;
	const float width = rect.size.x * static_cast<float>(inside);
	godot::Color within = wear.fill;
	within.a *= over ? WITHIN_ALPHA : 1.0f;
	set(WITHIN, godot::Rect2(rect.position, godot::Vector2(width, rect.size.y)), within);
	if (!over) {
		set(PAST, godot::Rect2(), wear.fill);
		set(MARK, godot::Rect2(), wear.mark);
		return;
	}
	set(PAST, godot::Rect2(rect.position + godot::Vector2(width, 0.0f), godot::Vector2(rect.size.x - width, rect.size.y)), wear.fill);
	const float mark = std::round(MARK_WIDTH * wear.scale);
	const float reach = std::round(MARK_REACH * wear.scale);
	set(MARK, godot::Rect2(rect.position + godot::Vector2(width - mark, -reach), godot::Vector2(mark, rect.size.y + reach * 2.0f)), wear.mark);
}

void BudgetMeter::hide() {
	for (const Bar bar : { TRACK, WITHIN, PAST, MARK }) {
		set(bar, godot::Rect2(), godot::Color());
	}
}

} // namespace gubbins
