#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/redactor.h"
#include "core/logic/value_format.h"
#include "core/logic/value_summary.h"
#include "modules/remote/logic/budget_run.h"
#include "modules/remote/logic/watch_events.h"
#include "modules/remote/logic/watch_limits.h"
#include "modules/remote/logic/watch_plan.h"

namespace gubbins::remote {

/// How a number of a figure or of a node is written.
struct WatchColumn {
	std::string name;
	logic::ValueUnit unit = logic::ValueUnit::NONE;
	int precision = 3;
};

enum class WatchEnd : std::uint8_t {
	RUNS,
	TIME_OVER,
	BY_AGENT,
	REPLACED, ///< By a watch with the same name.
	BY_PERSON,
	HEADSET, ///< The game began to run in a headset, where nobody sees the key.
	GAME_ENDED,
};

/// What the main thread tells of one watch, as plain values.
struct WatchTold {
	std::uint32_t id = 0;
	std::string name;
	WatchOn on = WatchOn::FIGURE;
	std::string when;
	/// The key that the person presses, for a watch on them.
	std::string key;
	std::vector<WatchColumn> columns;
	std::size_t worst_column = 0;
	bool reads_each_frame = false;
	WatchEnd end = WatchEnd::RUNS;
	/// No answer told yet that its time is over.
	bool is_end_new = false;
	std::int64_t began_usec = 0;
	/// When it ended, or 0 while it runs.
	std::int64_t ended_usec = 0;
	/// It asked for long frames, and since when it knows of them, or 0 where it does not yet.
	bool records_long_frames = false;
	std::int64_t long_frames_since_usec = 0;
	double left_s = 0.0;
	/// It has no time of its own, and ends with the game.
	bool is_whole_run = false;
	/// What it takes of the main thread in a frame.
	double cost_us = 0.0;
	WatchTally tally;
	/// The node values that have no node now, or had none at the end of the watch, and for how long.
	struct Gone {
		std::string name;
		double seconds = 0.0;
	};
	std::vector<Gone> gone;
	/// How long its condition was looked at, and for how much of that nobody knows whether it was true, because a value was missing.
	struct Unknown {
		std::int64_t looked_usec = 0;
		std::int64_t usec = 0;
		/// The value that was missing last, and why.
		std::size_t column = 0;
		NotJudged why = NotJudged::NO_VALUE;
	};
	Unknown unknown;
	/// For a watch on the budgets.
	std::optional<BudgetsTold> budgets;
};

/// What the main thread tells of the watches of an agent.
struct BoardTold {
	std::int64_t now_usec = 0;
	std::vector<WatchTold> watches;
	/// The events that are asked for, and for each watch its first, worst and last one. In the order of their numbers.
	std::vector<WatchEvent> events;
	/// The numbers of those that no answer told yet, and how many more of these there are.
	std::vector<std::int64_t> fresh;
	std::int64_t more_fresh = 0;
	WatchLimits limits;
};

/// `value` as Redline writes it, or "not measured".
std::string number_text(double value, logic::ValueUnit unit, int precision);
/// The line of a watch, without its events: `low_fps (fps < 30 for 1s): 3 events, 84 s left, 1.2 us a frame`.
std::string watch_line(const WatchTold &watch, std::int64_t now_usec);
/// What a watch for the whole run says of it, in one line: for a watch on the budgets how each was kept, else `watch_line`.
std::string run_text(const WatchTold &watch, std::int64_t now_usec);
/// The same for the person at the game.
std::string line_for_person(const WatchTold &watch, std::int64_t now_usec);
/// `value` as the worst one of an event of `watch`: "fps 12 fps", "48.0 ms".
std::string worst_text(const WatchTold &watch, double value);
/// The worst value of `event`, with the budget that it broke.
std::string worst_text(const WatchTold &watch, const WatchEvent &event);
/// The summary of each watch, then the new events.
logic::TextEntries board_text(const BoardTold &board);
/// The rows of `record`, each with its time from `zero_usec`. `zero` names that time: "its begin".
void add_rows(logic::TextEntries &text, const WatchRecord &record, const std::vector<WatchColumn> &columns, std::int64_t zero_usec, std::string_view zero);
/// One event with its record.
logic::TextEntries event_text(const BoardTold &board, const WatchEvent &event);
/// What became of the picture of an event, or empty for one without.
std::string picture_text(const EventPicture &picture);
/// Each limit with its range and who set it.
std::string limits_text(const WatchLimits &limits);

/// What a figure read, for its line in an answer.
struct FigureTold {
	WatchColumn column;
	double now = 0.0;
	logic::ValueSummary summary;
	double seconds = 0.0;
	bool is_every_frame = false;
};
std::string figure_line(const FigureTold &figure);

} // namespace gubbins::remote
