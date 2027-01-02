#pragma once

#include <string>
#include <vector>

#include "modules/remote/logic/budget_run.h"
#include "modules/remote/logic/watch_texts.h"

namespace gubbins::remote {

/// Why a figure is not judged: "the game has no window".
const char *not_judged_text(NotJudged why);
/// What a run says of its budgets, in one line: the broken ones first, then those that were over in short spells, each with its
/// worst value. `columns` are those of the watch.
std::string budgets_text(const BudgetsTold &told, const std::vector<WatchColumn> &columns);
/// The same as a line of its own, which comes again and again: of the figures that were not measured it has only the count for each
/// reason.
std::string run_budgets_text(const BudgetsTold &told, const std::vector<WatchColumn> &columns);

} // namespace gubbins::remote
