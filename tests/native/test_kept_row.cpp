// Pins the row of a budget watch that waits for the rate of the screen. The regressions each catches: a game that comes to a
// slower screen and counts as over its budget, a row that is lost or counted twice because its answer comes late, and the
// last row lost as the watch ends.
#include <cstdint>
#include <limits>
#include <vector>

#include <doctest/doctest.h>

#include "core/logic/kept_screen_rate.h"
#include "fake_rate_reader.h"
#include "modules/remote/logic/budget_run.h"
#include "modules/remote/logic/kept_row.h"

using namespace gubbins;
using namespace gubbins::remote;
using Row = BudgetJudge::Row;

namespace {

constexpr std::int64_t ROW_USEC = 250'000;
constexpr std::int64_t FRAME_USEC = 16'000;
constexpr double NONE = std::numeric_limits<double>::quiet_NaN();

/// A watch on the time of the frame against 20 ms, in a game whose screen holds it.
class Watch {
public:
	Watch() {
		run.add_figure(0, true);
		run.set_budget(0, 20.0);
		rate_.hz(screen.now_usec);
	}

	/// A row with this mean frame and work, in the frame in which it ends.
	void begin(double mean_ms, double work_ms) {
		end();
		row_start_usec_ += ROW_USEC;
		screen.now_usec = row_start_usec_;
		mean_ms_ = mean_ms;
		work_ms_ = work_ms;
		run.add_time(false, screen.now_usec);
		kept_.begin(screen.now_usec);
		judge();
	}
	void next_frame() {
		screen.now_usec += FRAME_USEC;
		judge();
	}
	/// The values of the row go.
	void end() {
		kept_.judge_now([this] { work_out(); }, [this](std::int64_t usec) { note(usec); });
	}

	FakeScreen screen{ .hz = 60.0, .now_usec = 1'000'000 };
	BudgetRun run;
	/// When each noted row ended, and what it was.
	std::vector<std::int64_t> noted;
	std::vector<Row> rows;

private:
	bool work_out() {
		const logic::Pace pace{ .mean_frame_ms = mean_ms_, .cap_ms = 1000.0 / rate_.hz(screen.now_usec), .slowest_ms = NONE, .waits_in_draw = false };
		row_ = budget_row(BudgetKind::FRAME, mean_ms_, 20.0, true, { mean_ms_, NONE, work_ms_, work_ms_ }, pace);
		return row_.row == Row::OVER;
	}
	void judge() {
		kept_.judge([this] { return work_out(); }, [this](std::int64_t usec) { return rate_.is_known_since(usec, screen.now_usec); }, [this](std::int64_t usec) { note(usec); });
	}
	void note(std::int64_t usec) {
		run.add_row(0, row_, usec);
		noted.push_back(usec);
		rows.push_back(row_.row);
	}

	logic::KeptScreenRate<FakeRateReader> rate_{ screen };
	KeptRow kept_;
	BudgetRow row_;
	double mean_ms_ = 0.0;
	double work_ms_ = 0.0;
	std::int64_t row_start_usec_ = screen.now_usec;
};

} // namespace

TEST_CASE("a row within its budget waits for nothing") {
	Watch watch;
	watch.begin(16.7, 5.0);
	CHECK(watch.rows == std::vector{ Row::WITHIN });
	CHECK(watch.screen.asked == 0);
}

TEST_CASE("a game that comes to a slower screen is not over its budget") {
	Watch watch;
	watch.screen.hz = 30.0;
	watch.begin(33.3, 5.0);
	const std::int64_t ended = watch.screen.now_usec;
	CHECK(watch.noted.empty());
	watch.screen.answer();
	watch.next_frame();
	CHECK(watch.rows == std::vector{ Row::WITHIN });
	CHECK(watch.noted == std::vector{ ended });
	watch.next_frame();
	watch.end();
	CHECK(watch.noted.size() == 1);
	CHECK(watch.run.told().budgets[0].over_usec == 0);
}

TEST_CASE("a rate that comes at once is the one that judges the row") {
	Watch watch;
	watch.screen.answers_at_once = true;
	watch.screen.hz = 30.0;
	watch.begin(33.3, 5.0);
	CHECK(watch.rows == std::vector{ Row::WITHIN });
	CHECK(watch.screen.asked == 1);
}

TEST_CASE("two rows whose answers come late count once each") {
	Watch watch;
	// The first answer needs more than a frame, the second does not come before the next row.
	watch.begin(33.3, 30.0);
	watch.next_frame();
	CHECK(watch.noted.empty());
	watch.screen.answer();
	watch.next_frame();
	CHECK(watch.noted.size() == 1);
	watch.begin(33.3, 30.0);
	watch.next_frame();
	CHECK(watch.noted.size() == 1);
	watch.begin(16.7, 5.0);
	CHECK(watch.rows == std::vector{ Row::OVER, Row::OVER, Row::WITHIN });
	CHECK(watch.noted[1] - watch.noted[0] == ROW_USEC);
	CHECK(watch.noted[2] - watch.noted[1] == ROW_USEC);
	// Nobody knows how long the first row of a run was.
	CHECK(watch.run.told().budgets[0].over_usec == ROW_USEC);
	CHECK(watch.run.told().budgets[0].measured_usec == 2 * ROW_USEC);
}

TEST_CASE("a row that waits as the watch ends is judged with the rate that is kept") {
	Watch watch;
	watch.begin(16.7, 5.0);
	watch.begin(33.3, 30.0);
	CHECK(watch.noted.size() == 1);
	watch.end();
	CHECK(watch.rows == std::vector{ Row::WITHIN, Row::OVER });
	CHECK(watch.run.told().budgets[0].over_usec == ROW_USEC);
	watch.end();
	CHECK(watch.noted.size() == 2);
}

TEST_CASE("a row that was never judged is lost, and the one after it is judged once") {
	KeptRow kept;
	std::vector<std::int64_t> noted;
	const auto note = [&noted](std::int64_t usec) { noted.push_back(usec); };
	kept.begin(ROW_USEC);
	kept.judge_now([] {}, note);
	CHECK(noted.empty());

	kept.begin(2 * ROW_USEC);
	for (int frame = 0; frame < 3; ++frame) {
		kept.judge([] { return false; }, [](std::int64_t) { return true; }, note);
		CHECK_FALSE(kept.is_there());
	}
	kept.judge_now([] {}, note);
	CHECK(noted == std::vector<std::int64_t>{ 2 * ROW_USEC });
}
