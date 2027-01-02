#include "modules/remote/logic/budget_run.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gubbins::remote {

double BudgetRun::budget(std::size_t index) const {
	const Figure &figure = figures_[index];
	return figure.now == NONE ? std::numeric_limits<double>::quiet_NaN() : figure.judged[figure.now].budget;
}

bool BudgetRun::set_budget(std::size_t index, double budget) {
	Figure &figure = figures_[index];
	// As `logic::band_of` has it.
	const bool is_one = budget > 0.0;
	if (is_one ? figure.now != NONE && figure.judged[figure.now].budget == budget : figure.now == NONE) {
		return false;
	}
	const bool was_open = figure.now != NONE && figure.judged[figure.now].judge.update(BudgetJudge::Row::NOT_MEASURED, 0.0, 0) == BudgetJudge::Change::LOST;
	figure.now = NONE;
	if (!is_one) {
		figure.why = NotJudged::NO_BUDGET;
		return was_open;
	}
	figure.why = figure.why == NotJudged::STARTS ? NotJudged::STARTS : NotJudged::TOO_SHORT;
	const auto known = std::find_if(figure.judged.begin(), figure.judged.end(), [budget](const Judged &one) { return one.budget == budget; });
	if (known != figure.judged.end()) {
		figure.now = static_cast<std::size_t>(known - figure.judged.begin());
	} else if (figure.judged.size() < MOST_BUDGETS) {
		figure.now = figure.judged.size();
		figure.judged.push_back({ budget, BudgetJudge(figure.higher_is_worse, figure.sustain_usec) });
	} else {
		figure.why = NotJudged::MANY_BUDGETS;
	}
	return was_open;
}

BudgetJudge::Change BudgetRun::add_row(std::size_t index, const BudgetRow &row, std::int64_t now_usec) {
	Figure &figure = figures_[index];
	if (figure.now == NONE) {
		return BudgetJudge::Change::NONE;
	}
	figure.why = row.row == BudgetJudge::Row::NOT_MEASURED || row.row == BudgetJudge::Row::HIDDEN ? row.why : NotJudged::TOO_SHORT;
	return figure.judged[figure.now].judge.update(row.row, row.value, now_usec);
}

void BudgetRun::add_time(bool is_refused, std::int64_t now_usec) {
	const std::int64_t since = last_usec_ == 0 ? 0 : now_usec - last_usec_;
	last_usec_ = now_usec;
	timed_usec_ += since;
	refused_usec_ += is_refused ? since : 0;
}

BudgetsTold BudgetRun::told() const {
	BudgetsTold told;
	for (const Figure &figure : figures_) {
		for (const Judged &one : figure.judged) {
			told.budgets.push_back({ figure.column, one.budget, one.judge.verdict(), one.judge.measured_usec(), one.judge.over_share(), one.judge.has_hidden(), one.judge.over_usec(), one.judge.longest_usec(), one.judge.has_cut_row(), one.judge.worst(), figure.why });
		}
		if (figure.why == NotJudged::MANY_BUDGETS) {
			told.budgets.push_back({ .column = figure.column, .budget = std::numeric_limits<double>::quiet_NaN(), .why = figure.why });
		}
	}
	told.refused_share = timed_usec_ == 0 ? 0.0 : static_cast<double>(refused_usec_) / static_cast<double>(timed_usec_);
	return told;
}

} // namespace gubbins::remote
