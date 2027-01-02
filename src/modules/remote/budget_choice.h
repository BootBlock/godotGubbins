#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_need.h"
#include "modules/remote/logic/budget_row.h"
#include "modules/remote/logic/watch_plan.h"

namespace gubbins {
class GubbinsHost;
} // namespace gubbins

namespace gubbins::remote {

/// The figures that judging a part of the frame needs: the mean frame, its work, its physics and its process step.
inline constexpr std::array<const char *, 4> FRAME_FIGURES{ "frame.mean", "work.mean", "physics.mean", "process.mean" };

BudgetKind budget_kind_of(const Figure &figure);
/// Whether judging `figure` needs `FRAME_FIGURES`. They are read for nothing else.
inline bool needs_frame_figures(const Figure &figure) {
	return budget_kind_of(figure) != BudgetKind::PLAIN;
}
/// What must be there to judge `figure`. The times of the frame are measured without a window too, but no budget is for them there.
FigureNeed need_to_judge(const Figure &figure);
constexpr NotJudged not_judged(Undrawn why) {
	return why == Undrawn::NO_WINDOW ? NotJudged::NO_WINDOW : NotJudged::MINIMISED;
}
/// How long the budget must be broken until that is told: longer where one reading stands for a long time.
std::int64_t sustain_of(const Figure &figure);

/// The figures with a budget in force, for a watch that names none: one for each budget, and each row of the game's own
/// sources. Without the frames a second where the time of the frame has a budget, because both are one fact.
std::vector<std::string> budgeted_figures(const GubbinsHost &host);
/// Whether `figure` is left out of them for that reason.
bool is_told_by_frame(const Figure &figure, const GubbinsHost &host);

/// Puts the figures that have a budget into the columns of `plan`, or only those that it names, and after them
/// `FRAME_FIGURES` where one of them needs those. Answers the reason where there is none.
std::string choose_budgets(WatchPlan &plan);

} // namespace gubbins::remote
