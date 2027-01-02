// Pins what a run says of its budgets. The regressions each catches: a frame that only a cap holds and that counts as broken,
// work over the budget that a slow cap hides, the time of the draw that is a wait, a verdict of one budget that is told of
// another, a figure that was judged for 10 s and reads as held for the whole run, and a game that hides its faults because it
// never lets itself be judged.
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "modules/remote/logic/budget_texts.h"

using namespace gubbins;
using namespace gubbins::remote;
using Row = BudgetJudge::Row;

namespace {

constexpr double NONE = std::numeric_limits<double>::quiet_NaN();
constexpr std::int64_t SECOND = 1'000'000;
constexpr std::int64_t ROW_USEC = 250'000;

/// The row of the whole frame against 16 ms, with a cap of `cap_ms`.
BudgetRow frame_row(double mean_ms, double work_ms, double cap_ms) {
	return budget_row(BudgetKind::FRAME, mean_ms, 16.0, true, { mean_ms, NONE, work_ms, work_ms }, { mean_ms, cap_ms, NONE, false });
}

const std::vector<WatchColumn> COLUMNS{ { "frame.mean", logic::ValueUnit::MILLISECONDS, 1 }, { "nodes", logic::ValueUnit::COUNT, 0 }, { "gpu", logic::ValueUnit::MILLISECONDS, 1 } };

class Run {
public:
	Run() {
		for (std::size_t column = 0; column < COLUMNS.size(); ++column) {
			run.add_figure(column, true);
		}
		run.set_budget(0, 16.0);
		run.set_budget(1, 1000.0);
		run.set_budget(2, 12.0);
	}
	/// `seconds` in which each figure has the row that it has in `rows`.
	void give(int seconds, const std::array<BudgetRow, 3> &rows, bool is_refused = false) {
		for (const std::int64_t end = now_usec_ + seconds * SECOND; now_usec_ < end;) {
			give_row(rows, ROW_USEC, is_refused);
		}
	}
	/// One row that takes `length_usec`.
	void give_row(const std::array<BudgetRow, 3> &rows, std::int64_t length_usec = ROW_USEC, bool is_refused = false) {
		now_usec_ += length_usec;
		run.add_time(is_refused, now_usec_);
		for (std::size_t index = 0; index < rows.size(); ++index) {
			run.add_row(index, rows[index], now_usec_);
		}
	}
	std::string text() const { return budgets_text(run.told(), COLUMNS); }
	bool says(const char *words) const { return text().find(words) != std::string::npos; }

	BudgetRun run;

private:
	std::int64_t now_usec_ = SECOND;
};

constexpr BudgetRow WITHIN{ Row::WITHIN, 1.0 };
constexpr BudgetRow NO_WINDOW{ .why = NotJudged::NO_WINDOW };

} // namespace

TEST_CASE("a frame that only a cap holds is within its budget, and its work is judged") {
	CHECK(frame_row(33.3, 5.0, 33.3).row == Row::WITHIN);
	const BudgetRow over = frame_row(33.3, 20.0, 33.3);
	CHECK(over.row == Row::OVER);
	CHECK(over.value == 20.0);
	CHECK(frame_row(33.3, 5.0, 0.0).row == Row::OVER);
	CHECK(frame_row(15.0, 5.0, 0.0).row == Row::WITHIN);
	CHECK(frame_row(NONE, NONE, 0.0).row == Row::NOT_MEASURED);
}

TEST_CASE("a frame is judged as it is where the cap does not hold it") {
	// 123 frames a second with vertical sync at 60, against a budget for 240.
	const logic::FrameTimes frame{ 8.12, NONE, 5.0, 0.6 };
	const logic::Pace setting_only{ 8.12, 16.67, NONE, true };
	const BudgetRow row = budget_row(BudgetKind::FRAME, 8.12, 4.17, true, frame, setting_only);
	CHECK(row.row == Row::OVER);
	CHECK(row.value == 8.12);
	CHECK(budget_row(BudgetKind::DRAW, 4.4, 4.0, true, frame, setting_only).row == Row::OVER);
	CHECK(budget_row(BudgetKind::WORK, 5.0, 12.0, true, frame, setting_only).row == Row::WITHIN);
}

TEST_CASE("the frames a second are judged as the time of the frame") {
	const logic::FrameTimes frame{ 33.3, NONE, 5.0, 5.0 };
	CHECK(budget_row(BudgetKind::RATE, 30.0, 60.0, false, frame, { 33.3, 33.3, NONE, false }).row == Row::WITHIN);
	CHECK(budget_row(BudgetKind::RATE, 30.0, 60.0, false, frame, { 33.3, 0.0, NONE, false }).row == Row::OVER);
}

TEST_CASE("a wait inside the draw is not judged") {
	const logic::FrameTimes frame{ 16.6, NONE, 15.0, 2.0 };
	const logic::Pace waits{ 16.6, 16.6, NONE, true };
	CHECK(budget_row(BudgetKind::DRAW, 13.0, 4.0, true, frame, waits).why == NotJudged::CAP);
	CHECK(budget_row(BudgetKind::WORK, 15.0, 12.0, true, frame, waits).why == NotJudged::CAP);
	CHECK(budget_row(BudgetKind::DRAW, 13.0, 4.0, true, frame, { 16.6, 0.0, NONE, false }).row == Row::OVER);
	// What the scripts take is no wait.
	CHECK(budget_row(BudgetKind::WORK, 15.0, 12.0, true, { 16.6, NONE, 15.0, 13.0 }, waits).row == Row::OVER);
}

TEST_CASE("a frame that waits in the draw for a screen slower than the budget is neither held nor broken") {
	const logic::FrameTimes frame{ 16.6, NONE, 15.0, 2.0 };
	const logic::Pace screen{ 16.6, 16.6, NONE, true };
	CHECK(budget_row(BudgetKind::FRAME, 16.6, 8.3, true, frame, screen).row == Row::HIDDEN);
	CHECK(budget_row(BudgetKind::RATE, 60.2, 120.0, false, frame, screen).row == Row::HIDDEN);
	CHECK(budget_row(BudgetKind::FRAME, 16.6, 8.3, true, { 16.6, NONE, 15.0, 9.0 }, screen).row == Row::OVER);
	// A screen of 59.94 Hz is as fast as a budget of 60 frames a second.
	CHECK(budget_row(BudgetKind::FRAME, 16.69, 16.67, true, { 16.69, NONE, 15.0, 2.0 }, { 16.69, 16.683, NONE, true }).row == Row::WITHIN);
}

TEST_CASE("a value that may not fall is over its budget below it") {
	CHECK(budget_row(BudgetKind::PLAIN, 5.0, 10.0, false, {}, {}).row == Row::OVER);
	CHECK(budget_row(BudgetKind::PLAIN, 10.0, 10.0, false, {}, {}).row == Row::WITHIN);
	CHECK(budget_row(BudgetKind::PLAIN, NONE, 10.0, true, {}, {}).row == Row::NOT_MEASURED);
}

TEST_CASE("the line names what is broken, what was over in short spells, and what nobody knows") {
	Run run;
	run.give(4, { BudgetRow{ Row::OVER, 21.3 }, WITHIN, NO_WINDOW });
	for (int spell = 0; spell < 10; ++spell) {
		run.give(3, { WITHIN, WITHIN, NO_WINDOW });
		run.give(1, { WITHIN, BudgetRow{ Row::OVER, 1180.0 }, NO_WINDOW });
	}
	CHECK(run.text() == "budgets (43 s judged): 1 broken: frame.mean worst 21.3 ms (budget 16.0 ms). 1 over in short spells: nodes 23 % of the time, longest 1.00 s, worst 1,180 (budget 1,000). "
						"1 not measured: gpu (the game has no window).");
	CHECK_FALSE(run.says("held"));
}

TEST_CASE("a figure that is held tells of the moment that it was over its budget") {
	Run run;
	run.give(4, { WITHIN, WITHIN, WITHIN });
	run.give_row({ WITHIN, BudgetRow{ Row::OVER, 1180.0 }, WITHIN });
	run.give(5, { WITHIN, WITHIN, WITHIN });
	CHECK(run.text() == "budgets (9 s judged): 3 held. Held, but not all the time: nodes over its budget for 0.25 s in all, worst 1,180 (budget 1,000).");
	const BudgetsTold told = run.run.told();
	CHECK(told.budgets[1].over_usec == ROW_USEC);
	CHECK(told.budgets[1].worst == 1180.0);
	CHECK(told.budgets[0].over_usec == 0);
	run.give_row({ BudgetRow{ Row::OVER, 300.0 }, WITHIN, WITHIN }, 3 * SECOND);
	CHECK(run.says("frame.mean over its budget for at least 0.50 s in all, worst 300.0 ms (budget 16.0 ms), nodes over its budget for 0.25 s"));
}

TEST_CASE("a first row over the budget is told, although nobody knows its length") {
	Run run;
	run.give(4, { WITHIN, NO_WINDOW, WITHIN });
	run.give_row({ WITHIN, BudgetRow{ Row::OVER, 1180.0 }, WITHIN });
	run.give(5, { WITHIN, WITHIN, WITHIN });
	CHECK(run.says("3 held (nodes only for 5 s). Held, but not all the time: nodes over its budget for a moment, worst 1,180 (budget 1,000)."));
}

TEST_CASE("a figure that was judged for a part of the run gives its own time") {
	Run run;
	run.give(10, { WITHIN, WITHIN, WITHIN });
	run.give(190, { NO_WINDOW, WITHIN, WITHIN });
	CHECK(run.text() == "budgets (3 min 19 s judged): 3 held (frame.mean only for 9 s).");
}

TEST_CASE("each budget that was in force has its own verdict") {
	Run run;
	run.give(5, { BudgetRow{ Row::OVER, 21.3 }, WITHIN, WITHIN });
	CHECK(run.run.set_budget(0, 33.0));
	run.give(5, { WITHIN, WITHIN, WITHIN });
	CHECK_FALSE(run.run.set_budget(0, 33.0));
	CHECK(run.says("1 broken: frame.mean worst 21.3 ms (budget 16.0 ms, judged for 4 s)"));
	CHECK(run.says("3 held (frame.mean at 33.0 ms only for 4 s)"));
	// Back to the first one: it goes on, and there is no third.
	CHECK_FALSE(run.run.set_budget(0, 16.0));
	CHECK(run.run.told().budgets.size() == 4);
}

TEST_CASE("a budget that changes all the time takes no more room") {
	Run run;
	for (int step = 1; step < 100; ++step) {
		run.run.set_budget(0, step);
	}
	CHECK(run.run.told().budgets.size() == BudgetRun::MOST_BUDGETS + 3);
	CHECK(run.says("its budget changed too often"));
}

TEST_CASE("a game that asked not to be judged is named with its share") {
	Run run;
	run.give(4, { WITHIN, WITHIN, WITHIN });
	CHECK_FALSE(run.says("asked"));
	constexpr BudgetRow REFUSED{ .why = NotJudged::GAME_SAYS_NO };
	run.give(12, { REFUSED, REFUSED, REFUSED }, true);
	CHECK(run.says("The game asked not to be judged for 76 % of the time."));
}

TEST_CASE("a watch that does not judge yet says so for each figure") {
	CHECK(Run().text() == "budgets (0 s judged): 3 not measured: frame.mean, nodes, gpu (the watch does not judge yet, see `after_s`).");
}

TEST_CASE("a share is the least where the frame cap hid the rest") {
	Run run;
	constexpr BudgetRow HIDDEN{ .row = Row::HIDDEN, .why = NotJudged::CAP };
	for (int dip = 0; dip < 4; ++dip) {
		run.give(9, { HIDDEN, WITHIN, WITHIN });
		run.give(1, { BudgetRow{ Row::OVER, 25.0 }, WITHIN, WITHIN });
	}
	CHECK(run.says("frame.mean at least 10 % of the time, longest at least 1.00 s, worst 25.0 ms (budget 16.0 ms, judged for 4 s)"));
}

TEST_CASE("a run of one second says nothing of its budgets") {
	Run run;
	run.give(1, { WITHIN, WITHIN, WITHIN });
	CHECK_FALSE(run.says("held"));
	CHECK(run.says("not judged for long enough"));
}

TEST_CASE("the line of a run counts what was not measured, with each reason") {
	Run run;
	CHECK(run_budgets_text(run.run.told(), COLUMNS) == "Budgets in this run (0 s judged): 3 not measured (the watch does not judge yet, see `after_s`).");
	run.give(4, { NO_WINDOW, BudgetRow{ .why = NotJudged::CAP }, NO_WINDOW });
	CHECK(run_budgets_text(run.run.told(), COLUMNS) == "Budgets in this run (0 s judged): 3 not measured: 2 (the game has no window), 1 (the wait for the frame cap hides it).");
}

TEST_CASE("figures that are not measured for one reason have it once") {
	Run run;
	run.give(4, { NO_WINDOW, BudgetRow{ .why = NotJudged::CAP }, NO_WINDOW });
	CHECK(run.says("3 not measured: frame.mean, gpu (the game has no window); nodes (the wait for the frame cap hides it)."));
}
