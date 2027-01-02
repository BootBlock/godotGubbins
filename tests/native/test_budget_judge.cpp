// Pins when a budget is broken, held or not measured. The regressions each catches: a break for one slow moment, a break
// that ends as the figure dips for a moment, time without a measurement that counts as held or as broken, one long load that
// counts as a break, a run that says "held" although the budget was broken before, and one that hides a fault which comes
// and goes.
#include <cstdint>

#include <doctest/doctest.h>

#include "modules/remote/logic/budget_judge.h"

using namespace gubbins::remote;
using Change = BudgetJudge::Change;
using Row = BudgetJudge::Row;
using Verdict = BudgetJudge::Verdict;

namespace {

constexpr std::int64_t ROW_USEC = 250'000;
constexpr int SUSTAIN_ROWS = static_cast<int>(BudgetJudge::SUSTAIN_USEC / ROW_USEC);

/// Gives rows one after the other, and answers the change of the last one. None before it may change anything.
class Rows {
public:
	explicit Rows(bool higher_is_worse = true, std::int64_t sustain_usec = BudgetJudge::SUSTAIN_USEC) : judge(higher_is_worse, sustain_usec) {}

	Change give(Row row, int count, double value = 1.0) {
		Change change = Change::NONE;
		for (int index = 0; index < count; ++index) {
			CHECK(change == Change::NONE);
			now_usec_ += ROW_USEC;
			change = judge.update(row, value, now_usec_);
		}
		return change;
	}

	Change give_long(Row row, std::int64_t usec) {
		now_usec_ += usec;
		return judge.update(row, 1.0, now_usec_);
	}

	std::int64_t now_usec() const { return now_usec_; }

	BudgetJudge judge;

private:
	std::int64_t now_usec_ = 9'000'000;
};

} // namespace

TEST_CASE("a budget breaks only after two seconds over it, and holds only after two seconds within it") {
	Rows rows;
	CHECK(rows.give(Row::WITHIN, 1) == Change::NONE);
	CHECK(rows.give(Row::OVER, SUSTAIN_ROWS - 1) == Change::NONE);
	CHECK(rows.give(Row::WITHIN, 1) == Change::NONE);
	CHECK(rows.give(Row::OVER, SUSTAIN_ROWS) == Change::BROKEN);
	CHECK(rows.judge.is_open());
	CHECK(rows.give(Row::WITHIN, SUSTAIN_ROWS - 1) == Change::NONE);
	CHECK(rows.give(Row::OVER, 1) == Change::NONE);
	CHECK(rows.judge.is_open());
	CHECK(rows.give(Row::WITHIN, SUSTAIN_ROWS) == Change::MENDED);
	CHECK_FALSE(rows.judge.is_open());
	// The run still had a break.
	CHECK(rows.judge.verdict() == Verdict::BROKEN);
}

TEST_CASE("time without a measurement ends a break and counts for nothing") {
	Rows rows;
	rows.give(Row::WITHIN, 1);
	rows.give(Row::OVER, SUSTAIN_ROWS);
	CHECK(rows.give(Row::NOT_MEASURED, 1) == Change::LOST);
	CHECK(rows.give(Row::NOT_MEASURED, 40) == Change::NONE);
	// The first row after it does not cover the time before it.
	CHECK(rows.give(Row::OVER, SUSTAIN_ROWS) == Change::NONE);
	CHECK(rows.give(Row::OVER, 1) == Change::BROKEN);
}

TEST_CASE("a run says held only where a break had the time to show") {
	Rows rows;
	rows.give(Row::NOT_MEASURED, 100);
	CHECK(rows.judge.verdict() == Verdict::NOT_MEASURED);
	rows.give(Row::WITHIN, SUSTAIN_ROWS);
	CHECK(rows.judge.verdict() == Verdict::NOT_MEASURED);
	rows.give(Row::WITHIN, 1);
	CHECK(rows.judge.verdict() == Verdict::HELD);
}

TEST_CASE("one load of any length is no break") {
	Rows rows;
	rows.give(Row::WITHIN, 20);
	CHECK(rows.give_long(Row::OVER, 30'000'000) == Change::NONE);
	CHECK(rows.judge.longest_usec() == BudgetJudge::MOST_ROW_USEC);
	CHECK(rows.give(Row::WITHIN, 1) == Change::NONE);
}

TEST_CASE("a figure that is over its budget again and again is not held") {
	Rows rows;
	rows.give(Row::WITHIN, 1);
	for (int spell = 0; spell < 10; ++spell) {
		rows.give(Row::WITHIN, 6);
		rows.give(Row::OVER, 2, spell == 4 ? 7.0 : 5.0);
	}
	CHECK(rows.judge.verdict() == Verdict::IN_SPELLS);
	CHECK(rows.judge.over_share() == doctest::Approx(0.25));
	CHECK(rows.judge.longest_usec() == 2 * ROW_USEC);
	CHECK(rows.judge.worst() == 7.0);
}

TEST_CASE("one row over the budget in a long run is noise") {
	Rows rows;
	rows.give(Row::WITHIN, 200);
	rows.give(Row::OVER, 1);
	rows.give(Row::WITHIN, 200);
	CHECK(rows.judge.verdict() == Verdict::HELD);
}

TEST_CASE("half a second over the budget is noise in a short run, and a row more is not") {
	Rows rows;
	rows.give(Row::WITHIN, 20);
	for (int row = 0; row < 2; ++row) {
		rows.give(Row::OVER, 1, 7.0);
		rows.give(Row::WITHIN, 9);
	}
	CHECK(rows.judge.over_usec() == BudgetJudge::MOST_ROW_USEC);
	CHECK(rows.judge.verdict() == Verdict::HELD);
	CHECK(rows.judge.worst() == 7.0);
	CHECK_FALSE(rows.judge.has_cut_row());
	rows.give(Row::OVER, 1);
	CHECK(rows.judge.verdict() == Verdict::IN_SPELLS);
	// And in a run that is long enough, the same time is less than the share.
	rows.give(Row::WITHIN, 300);
	CHECK(rows.judge.verdict() == Verdict::HELD);
}

TEST_CASE("one long row is noise and tells that it was longer, and two of them are not noise") {
	Rows rows;
	rows.give(Row::WITHIN, 20);
	rows.give_long(Row::OVER, 3'000'000);
	rows.give(Row::WITHIN, 1);
	CHECK(rows.judge.verdict() == Verdict::HELD);
	CHECK(rows.judge.over_usec() == BudgetJudge::MOST_ROW_USEC);
	CHECK(rows.judge.has_cut_row());
	rows.give_long(Row::OVER, 3'000'000);
	CHECK(rows.judge.verdict() == Verdict::IN_SPELLS);
	// The share has the whole length of each row: 6 s of 11.
	CHECK(rows.judge.over_share() == doctest::Approx(6.0 / 11.0));
}

TEST_CASE("the worst value of a figure that may not fall is its lowest") {
	Rows rows(false);
	for (const double value : { 50.0, 41.0, 48.0 }) {
		rows.give(Row::OVER, 1, value);
	}
	CHECK(rows.judge.worst() == 41.0);
}

TEST_CASE("one reading that stands for two seconds is no break") {
	Rows rows(true, 2 * BudgetJudge::SUSTAIN_USEC);
	rows.give(Row::WITHIN, 1);
	CHECK(rows.give(Row::OVER, SUSTAIN_ROWS + 1) == Change::NONE);
	CHECK(rows.give(Row::WITHIN, 1) == Change::NONE);
	CHECK(rows.give(Row::OVER, 2 * SUSTAIN_ROWS) == Change::BROKEN);
}

TEST_CASE("a break knows its begin and its worst value from before it was told") {
	Rows rows;
	rows.give(Row::WITHIN, 1);
	rows.give(Row::OVER, 1, 99.0);
	rows.give(Row::WITHIN, 1);
	const std::int64_t began = rows.now_usec();
	rows.give(Row::OVER, SUSTAIN_ROWS - 2, 80.0);
	CHECK(rows.give(Row::OVER, 2, 18.0) == Change::BROKEN);
	CHECK(rows.judge.break_began_usec() == began);
	CHECK(rows.judge.break_worst() == 80.0);
	// A moment within the budget does not end it.
	rows.give(Row::WITHIN, 1);
	rows.give(Row::OVER, 1, 90.0);
	CHECK(rows.judge.break_began_usec() == began);
	CHECK(rows.judge.break_worst() == 90.0);
	// And once it ended, its last row tells when.
	const std::int64_t ended = rows.now_usec();
	CHECK(rows.give(Row::WITHIN, SUSTAIN_ROWS) == Change::MENDED);
	CHECK(rows.judge.last_over_usec() == ended);
}

TEST_CASE("a figure that was over its budget whenever it was not hidden is never held") {
	Rows rows;
	rows.give(Row::HIDDEN, 1);
	for (int dip = 0; dip < 8; ++dip) {
		rows.give(Row::HIDDEN, 120);
		rows.give(Row::OVER, 1);
	}
	CHECK(rows.judge.over_share() < BudgetJudge::NOISE_SHARE);
	CHECK(rows.judge.verdict() == Verdict::IN_SPELLS);
}

TEST_CASE("time that a wait hides counts for the share, and is not judged") {
	Rows rows;
	rows.give(Row::HIDDEN, 1);
	for (int dip = 0; dip < 4; ++dip) {
		rows.give(Row::HIDDEN, 46);
		rows.give(Row::OVER, 4);
	}
	CHECK(rows.judge.verdict() == Verdict::IN_SPELLS);
	CHECK(rows.judge.over_share() == doctest::Approx(0.08));
	CHECK(rows.judge.measured_usec() == 16 * ROW_USEC);
	CHECK(rows.judge.has_hidden());
	CHECK(rows.give(Row::OVER, SUSTAIN_ROWS - 4) == Change::BROKEN);
	CHECK(rows.give(Row::HIDDEN, 1) == Change::LOST);
}
