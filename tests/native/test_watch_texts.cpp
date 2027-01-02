#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <string>

#include "core/logic/trigger_compiler.h"
#include "core/logic/trigger_evaluator.h"
#include "modules/remote/logic/watch_ring.h"
#include "modules/remote/logic/watch_texts.h"
#include "scripted_metrics.h"

using namespace gubbins::remote;
using gubbins::logic::ValueUnit;
using gubbins::test::ScriptedMetrics;
using namespace gubbins::trigger;

namespace {

constexpr std::int64_t SECOND = 1'000'000;

bool has(const std::string &text, const char *part) {
	CAPTURE(text);
	return text.find(part) != std::string::npos;
}

/// A watch on the frame rate with one event of 4 s, which began 10 s ago.
BoardTold board_with_event() {
	BoardTold board;
	board.now_usec = 100 * SECOND;
	WatchTold watch;
	watch.id = 1;
	watch.name = "slow";
	watch.when = "fps < 30";
	watch.columns = { { "fps", ValueUnit::FRAMES_PER_SECOND, 0 } };
	watch.left_s = 20.0;
	watch.tally = { .events = 1, .first = 1, .worst = 1, .last = 1 };
	board.watches.push_back(watch);
	WatchEvent event;
	event.number = 1;
	event.watch = 1;
	event.began_usec = 90 * SECOND;
	event.ended_usec = 94 * SECOND;
	event.worst = 12.0;
	board.events.push_back(event);
	return board;
}

} // namespace

TEST_CASE("the summary tells how often, when, how long and how bad") {
	BoardTold board = board_with_event();
	const std::string text = board_text(board).text;
	CHECK(has(text, "slow (fps < 30): 1 event, runs, 20.0 s left"));
	CHECK(has(text, "only #1: 10.0 s ago, true for 4.0 s, worst fps 12 fps"));
	CHECK_FALSE(has(text, "New events"));
	board.fresh = { 1 };
	board.events[0].ended_usec = WatchEvent::STILL_OPEN;
	CHECK(has(board_text(board).text, "New events:\n#1 slow: 10.0 s ago, still true"));
}

TEST_CASE("a watch for the whole run has no time left, and tells what its run was not") {
	WatchTold watch = board_with_event().watches.front();
	watch.is_whole_run = true;
	CHECK(run_text(watch, 0).starts_with("slow (fps < 30): 1 event, runs until the end of the game, "));
	watch.end = WatchEnd::GAME_ENDED;
	CHECK(run_text(watch, 0) == "slow (fps < 30): 1 event, ran until the end of the game.");
	watch.budgets = BudgetsTold();
	watch.budgets->budgets.push_back({ .budget = 30.0, .verdict = BudgetJudge::Verdict::HELD, .measured_usec = 9 * SECOND });
	CHECK(run_text(watch, 0) == "Budgets in this run (9 s judged): 1 held.");
	watch.end = WatchEnd::BY_PERSON;
	CHECK(run_text(watch, 0) == "Budgets in this run (9 s judged): 1 held. The watch is over: ended by the person at the game.");
}

TEST_CASE("a condition without its value is not measured, and never 0 events") {
	WatchTold watch = board_with_event().watches.front();
	watch.is_whole_run = true;
	watch.end = WatchEnd::GAME_ENDED;
	watch.tally = {};
	watch.unknown = { .looked_usec = 60 * SECOND, .missing_usec = 60 * SECOND, .why = NotJudged::NO_WINDOW };
	CHECK(run_text(watch, 0) == "slow (fps < 30): not measured: fps (the game has no window), ran until the end of the game.");
	watch.unknown.missing_usec = 12 * SECOND;
	CHECK(run_text(watch, 0) == "slow (fps < 30): 0 events, ran until the end of the game. Not measured for 12.0 s of 60.0 s: fps (the game has no window).");
	// The first rows of a figure often have none.
	watch.unknown.missing_usec = SECOND;
	CHECK(run_text(watch, 0) == "slow (fps < 30): 0 events, ran until the end of the game.");
}

TEST_CASE("a condition with a slope needs time, and no value is missing meanwhile") {
	ScriptedMetrics metrics{ "fps", "static_memory" };
	Program program;
	CompileError error;
	REQUIRE(compile("slope(static_memory, 30s) > 0", ExpressionKind::TRIGGER, metrics, program, error));
	constexpr std::int64_t ROW = SECOND / 4;
	ProgramState state(program, ROW);
	WatchTold watch = board_with_event().watches.front();
	watch.is_whole_run = true;
	watch.end = WatchEnd::GAME_ENDED;
	watch.tally = WatchTally();
	watch.columns.push_back({ "static_memory", ValueUnit::NONE, 0 });
	std::array<double, 2> row{};
	const auto run_to = [&](std::int64_t from_s, std::int64_t to_s) {
		for (std::int64_t now = from_s * SECOND + ROW; now <= to_s * SECOND; now += ROW) {
			row[1] += 1.0;
			watch.unknown.note(program, row, !std::isnan(evaluate(program, state, row, now)), ROW);
		}
	};
	run_to(0, 20);
	CHECK(run_text(watch, 0) == "slow (fps < 30): not measured: the condition needs more time, ran until the end of the game.");
	run_to(20, 60);
	CHECK_MESSAGE(has(run_text(watch, 0), "of 60.0 s: the condition needs more time."), run_text(watch, 0));
	// A value that is missing for longer is the reason.
	row[1] = std::numeric_limits<double>::quiet_NaN();
	run_to(60, 120);
	CHECK_MESSAGE(has(run_text(watch, 0), " of 120.0 s: static_memory (it has no value)."), run_text(watch, 0));
}

TEST_CASE("the line of a run tells what the watch did not see") {
	WatchTold watch = board_with_event().watches.front();
	watch.is_whole_run = true;
	watch.end = WatchEnd::GAME_ENDED;
	watch.tally.held_back = 5;
	watch.tally.held_worst = 9.0;
	watch.tally.hold_until_usec = 200 * SECOND;
	watch.gone = { { "Hero:speed", 12.0 } };
	CHECK(run_text(watch, 100 * SECOND) == "slow (fps < 30): 1 event, ran until the end of the game. Too quickly to keep each, 5 more came, worst fps 9 fps. Use a longer `for`, or a higher `events_a_minute`. Hero:speed had no value at the end of the watch: its node was gone for 12.0 s.");
}

TEST_CASE("the summary tells what the limits kept back") {
	BoardTold board = board_with_event();
	WatchTally &tally = board.watches[0].tally;
	tally.held_back = 3'412;
	tally.hold_until_usec = board.now_usec + 20 * SECOND;
	tally.dropped = 2;
	board.more_fresh = 7;
	const std::string text = board_text(board).text;
	CHECK(has(text, "On hold for 20.0 s: 3412 more came"));
	CHECK(has(text, "2 events and 0 records went"));
	CHECK(has(text, "7 older new events are not shown"));
	// A watch on the budgets refuses a `match`.
	board.watches[0].on = WatchOn::BUDGET;
	CHECK(has(board_text(board).text, "Use fewer `names`, or a higher `events_a_minute`"));
}

TEST_CASE("a figure without a value is not measured, never 0") {
	CHECK(number_text(std::numeric_limits<double>::quiet_NaN(), ValueUnit::MILLISECONDS, 2) == "not measured");
	FigureTold figure;
	figure.column = { "gpu", ValueUnit::MILLISECONDS, 2 };
	figure.now = std::numeric_limits<double>::quiet_NaN();
	CHECK(figure_line(figure) == "\ngpu: now not measured.");
}

TEST_CASE("a record has the rows before and after its event, with their own times") {
	WatchRing ring(1);
	for (std::int64_t row = 0; row < 200; ++row) {
		const std::array<double, 1> values{ static_cast<double>(row) };
		ring.add(row * SECOND / 4, values);
	}
	// The ring has the last 140 rows, so the first one it still knows is 60.
	const std::shared_ptr<const WatchRecord> whole = ring.record(0);
	REQUIRE(whole->times_usec.size() == WatchRing::ROWS);
	CHECK(whole->values.front() == 60.0f);
	CHECK(whole->bytes() <= WatchRing::bytes_of(1));
	const std::shared_ptr<const WatchRecord> late = ring.record(40 * SECOND);
	CHECK(late->times_usec.front() == 40 * SECOND);
	CHECK(late->values.front() == 160.0f);

	BoardTold board = board_with_event();
	board.events[0].began_usec = 45 * SECOND;
	board.events[0].record = whole;
	const std::string text = event_text(board, board.events[0]).text;
	CHECK(has(text, "\n0.00 | 180 fps"));
	CHECK(has(text, "\n-2.75 | 169 fps"));
	CHECK_FALSE(has(text, "\n-3.25 |"));
}

TEST_CASE("a watch on the person tells the agent and the person which key it is") {
	WatchTold watch;
	watch.name = "odd";
	watch.on = WatchOn::PERSON;
	watch.key = "F11";
	watch.left_s = 84.0;
	CHECK(watch_line(watch, 0).starts_with("odd (person, F11): "));
	CHECK(line_for_person(watch, 0) == "odd: waits for you to press F11.");
	watch.on = WatchOn::LOG;
	watch.key.clear();
	CHECK(line_for_person(watch, 0) == watch_line(watch, 0));
}

TEST_CASE("the text of an event says what became of its picture") {
	BoardTold board = board_with_event();
	const auto file = std::make_shared<PictureFile>();
	std::int64_t stopped_us = 0;
	const auto told = [&board, &file, &stopped_us](EventPicture::State state, std::string problem = {}) {
		board.events[0].picture = { state, file, std::move(problem), stopped_us };
		return event_text(board, board.events[0]).text;
	};
	CHECK_FALSE(has(told(EventPicture::State::NONE), "picture"));
	CHECK(has(told(EventPicture::State::NOT_ALLOWED), "--allow-picture"));
	CHECK(has(told(EventPicture::State::COMES), "Ask again"));
	CHECK(has(told(EventPicture::State::HERE), "`picture`: true"));
	CHECK_FALSE(has(told(EventPicture::State::HERE), "stopped the game"));
	stopped_us = 11'200;
	// The long frame is there, whatever became of the picture.
	for (const EventPicture::State state : { EventPicture::State::NOT_ALLOWED, EventPicture::State::COMES, EventPicture::State::HERE, EventPicture::State::FAILED, EventPicture::State::GONE }) {
		CHECK(has(told(state), "stopped the game for 12 ms"));
	}
	CHECK(has(told(EventPicture::State::FAILED, "Another picture was under way."), "It has no picture. Another picture was under way."));
	CHECK(has(told(EventPicture::State::GONE), "`picture_kib`"));
}

TEST_CASE("rows from before a column keep their numbers, and have none in it") {
	WatchRing ring(1);
	for (std::size_t index = 0; index < WatchRing::ROWS + 3; ++index) {
		const std::array<double, 1> row{ static_cast<double>(index) };
		ring.add(static_cast<std::int64_t>(index), row);
	}
	ring.widen(2);
	const std::array<double, 2> wide{ 500.0, 7.0 };
	ring.add(1'000, wide);
	const std::shared_ptr<const WatchRecord> record = ring.record(0);
	REQUIRE(record->values.size() == 2 * WatchRing::ROWS);
	CHECK(record->values[0] == 4.0f);
	CHECK(std::isnan(record->values[1]));
	CHECK(record->values[2 * WatchRing::ROWS - 1] == 7.0f);
}

TEST_CASE("a record that is still to come is not said to be gone") {
	BoardTold board = board_with_event();
	board.watches[0].on = WatchOn::BUDGET;
	board.events[0].broken = BrokenBudget{ 0, 60.0, false };
	board.events[0].noted_usec = board.now_usec - 5 * SECOND;
	const std::string text = event_text(board, board.events[0]).text;
	CHECK(has(text, "Its record comes 5 s after the watch noted it"));
	board.events[0].noted_usec = board.now_usec - 7 * SECOND;
	CHECK(has(event_text(board, board.events[0]).text, "gone"));
}
