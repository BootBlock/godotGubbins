#pragma once

#include <cstdint>

#include "core/logic/frame_state.h"
#include "modules/remote/logic/budget_judge.h"

namespace gubbins::remote {

/// What a budget is for. A wait for a frame cap is in the times of the frame, and is no cost of the game.
enum class BudgetKind : std::uint8_t {
	PLAIN, ///< The figure is judged as it is.
	FRAME, ///< The time of the frame.
	RATE, ///< The frames a second.
	WORK, ///< All work of the main thread.
	DRAW,
};

/// Why a figure is not judged now.
enum class NotJudged : std::uint8_t {
	NO_VALUE,
	STARTS, ///< The time `after_s` of the watch.
	NO_WINDOW,
	MINIMISED,
	ONLY_CHANGES, ///< The game draws a frame only where something changed.
	EXPERIMENT,
	OTHER_CLOCK, ///< The time of the game is fixed, slowed or quickened.
	PAUSED, ///< By Pitwall.
	GAME_SAYS_NO,
	CAP, ///< The wait for the frame cap hides it.
	NO_BUDGET, ///< It has none any more.
	MANY_BUDGETS,
	TOO_SHORT, ///< It is judged, and not yet for long enough to say more.
	COUNT,
};

/// One row of a figure as the judge wants it.
struct BudgetRow {
	BudgetJudge::Row row = BudgetJudge::Row::NOT_MEASURED;
	/// What was judged. Where a cap holds the frame, this is its work.
	double value = 0.0;
	NotJudged why = NotJudged::NO_VALUE;
};

/// Judges `value` of a figure against `budget`, with the times and the pace of the frames of the same row. Their
/// slowest frames do not count.
constexpr BudgetRow budget_row(BudgetKind kind, double value, double budget, bool higher_is_worse, const logic::FrameTimes &frame, const logic::Pace &pace) {
	const auto judged = [](bool is_over, double cost) { return BudgetRow{ is_over ? BudgetJudge::Row::OVER : BudgetJudge::Row::WITHIN, cost }; };
	const auto frame_cost = [&] { return pace.held() ? pace.certain_work_ms(frame.work_ms, frame.scripts_ms) : frame.mean_ms; };
	// The comparison is false for NAN.
	if (!(value == value)) {
		return {};
	}
	switch (kind) {
		case BudgetKind::FRAME:
			return judged(logic::frame_state(frame, pace, budget, 1.0) == logic::FrameState::OVER, frame_cost());
		case BudgetKind::RATE:
			return judged(logic::frame_state(frame, pace, 1000.0 / budget, 1.0) == logic::FrameState::OVER, 1000.0 / frame_cost());
		case BudgetKind::WORK: {
			const double certain = pace.certain_work_ms(value, frame.scripts_ms);
			if (certain <= budget && pace.may_hide_wait(value)) {
				return { .why = NotJudged::CAP };
			}
			return judged(certain > budget, certain);
		}
		case BudgetKind::DRAW:
			if (pace.may_hide_wait(value)) {
				return { .why = NotJudged::CAP };
			}
			break;
		case BudgetKind::PLAIN:
			break;
	}
	return judged(higher_is_worse ? value > budget : value < budget, value);
}

} // namespace gubbins::remote
