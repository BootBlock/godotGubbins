#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "modules/remote/logic/budget_row.h"

namespace gubbins::remote {

/// What a run says of one figure against one budget.
struct BudgetTold {
	/// Of the watch's columns.
	std::size_t column = 0;
	double budget = 0.0;
	BudgetJudge::Verdict verdict = BudgetJudge::Verdict::NOT_MEASURED;
	std::int64_t measured_usec = 0;
	double over_share = 0.0;
	/// A wait for the frame cap hid the figure for a part of the time, so the share and the times over the budget are the least.
	bool has_hidden = false;
	/// How long the figure was over its budget, in all and at the longest. Also one that is held can have been.
	std::int64_t over_usec = 0;
	std::int64_t longest_usec = 0;
	/// Both times are the least, because a row counts for no more than `BudgetJudge::MOST_ROW_USEC`.
	bool has_cut_row = false;
	/// Of the time over the budget, or NAN.
	double worst = std::numeric_limits<double>::quiet_NaN();
	/// Where the verdict is `NOT_MEASURED`.
	NotJudged why = NotJudged::NO_VALUE;
};

/// What a run says of all budgets.
struct BudgetsTold {
	std::vector<BudgetTold> budgets;
	/// The share of the run in which the game asked not to be judged.
	double refused_share = 0.0;
	/// Figures that got a budget after the watch began, and that it has no room for.
	std::size_t left_out = 0;
};

/// Judges the figures of a game against their budgets over a run. A budget can change as the game runs, and each that was in
/// force has its own verdict.
class BudgetRun {
public:
	/// Of one figure. A game that gives it more changes its budget all the time, and that is none.
	static constexpr std::size_t MOST_BUDGETS = 8;

	/// A figure with its column of the watch.
	void add_figure(std::size_t column, bool higher_is_worse, std::int64_t sustain_usec = BudgetJudge::SUSTAIN_USEC) { figures_.push_back({ column, higher_is_worse, sustain_usec }); }
	std::size_t figures() const { return figures_.size(); }
	/// The budget in force of the figure `index`, or NAN.
	double budget(std::size_t index) const;
	/// Puts `budget` in force for the figure `index`, NAN for none. Whether a break against the last one was open, which
	/// then ends as `BudgetJudge::Change::LOST`.
	bool set_budget(std::size_t index, double budget);
	BudgetJudge::Change add_row(std::size_t index, const BudgetRow &row, std::int64_t now_usec);
	/// Of the break that is open against the budget in force, or of the spell that may become one.
	const BudgetJudge &judge(std::size_t index) const { return figures_[index].judged[figures_[index].now].judge; }
	/// Time of the run that ends at `now_usec`, in which the game did or did not ask to be judged.
	void add_time(bool is_refused, std::int64_t now_usec);

	BudgetsTold told() const;

private:
	struct Judged {
		double budget = 0.0;
		BudgetJudge judge;
	};
	struct Figure {
		std::size_t column = 0;
		bool higher_is_worse = true;
		std::int64_t sustain_usec = BudgetJudge::SUSTAIN_USEC;
		/// The budgets that were in force, and the place of the one that is now, or `NONE`.
		std::vector<Judged> judged{};
		std::size_t now = NONE;
		NotJudged why = NotJudged::STARTS;
	};
	static constexpr std::size_t NONE = static_cast<std::size_t>(-1);

	std::vector<Figure> figures_;
	std::int64_t timed_usec_ = 0;
	std::int64_t refused_usec_ = 0;
	std::int64_t last_usec_ = 0;
};

} // namespace gubbins::remote
