#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/trigger_program.h"
#include "modules/remote/logic/json.h"

namespace gubbins::remote {

/// What a watch looks at.
enum class WatchOn : std::uint8_t {
	FIGURE, ///< Its condition over figures and values of nodes.
	LOG,
	FINDING,
	LONG_FRAME,
	PERSON, ///< The person at the game presses a key.
	BUDGET, ///< A figure is over the budget that the project has for it.
	COUNT,
};
/// The word that an agent gives for it.
std::string_view watch_on_name(WatchOn on);

/// How much a message or a finding matters, least first.
enum class WatchSeverity : std::uint8_t {
	LEAST, ///< Any output, or a finding that only informs.
	WARNING,
	MOST, ///< An error, or a critical finding.
};

/// What an agent asked a watch to do, checked as far as that needs no engine. The link's worker makes it.
struct WatchPlan {
	static constexpr std::size_t MOST_COLUMNS = 16;
	/// The figures that a watch on the budgets judges. It names no condition, and a project can have many budgets.
	static constexpr std::size_t MOST_BUDGETS = 32;
	static constexpr std::size_t MOST_NODE_VALUES = 4;
	/// A game that starts is slow, and that is no broken budget.
	static constexpr std::int64_t BUDGET_AFTER_S = 5;
	static constexpr std::int64_t DEFAULT_RUN_S = 120;
	static constexpr std::int64_t MOST_RUN_S = 3'600;

	/// A value of a node, which the condition calls `value.<name>`.
	struct NodeNumber {
		std::size_t column = 0;
		std::string path;
		std::string property;
	};

	std::string name;
	WatchOn on = WatchOn::FIGURE;
	/// The condition as the agent wrote it. Only a watch on figures has one.
	std::string when;
	/// The condition. Its slots are places in `columns`.
	trigger::Program program;
	/// The ids of the figures and the names of the node values that it reads and records.
	std::vector<std::string> columns;
	/// The last columns that a watch on the budgets reads and does not judge.
	std::size_t helpers = 0;
	/// A watch on the budgets without names: it judges each figure that has or gets a budget.
	bool judges_all = false;
	std::vector<NodeNumber> values;
	/// The column whose worst value an event tells, and whether the condition is true for low values. Nothing where the
	/// condition does not say that.
	std::size_t worst_column = 0;
	std::optional<bool> higher_is_worse;

	/// Only an event whose text has this.
	std::string match;
	WatchSeverity least = WatchSeverity::LEAST;
	/// The shortest long frame, or 0 for what the project calls a hitch.
	double over_ms = 0.0;
	/// The agent asked for the long frames around each event.
	bool has_long_frames = false;
	/// The agent wants none.
	bool is_without_long_frames = false;
	/// For a watch on the person: the key that it wants, or empty for a free one.
	std::string key;
	/// The user allowed pictures, so each moment that the person marks gets one.
	bool takes_pictures = false;
	std::int64_t run_s = DEFAULT_RUN_S;
	/// It ends with the game, whatever `run_s` says. The pitwall program begins such a watch in each game.
	bool is_whole_run = false;
	/// Nothing counts before this time of the watch.
	std::int64_t after_s = 0;

	/// What a person felt cannot be recorded again, and it has often been a long frame.
	bool records_long_frames() const { return has_long_frames || on == WatchOn::LONG_FRAME || (on == WatchOn::PERSON && !is_without_long_frames); }
	/// Whether there is no watch without them.
	bool needs_long_frames() const { return has_long_frames || on == WatchOn::LONG_FRAME; }
	/// Whether it reads its values in each frame, and not four times a second with the figures. A slope needs equal times
	/// between its values.
	bool reads_each_frame() const { return !values.empty() && program.slope_windows_usec.empty(); }
};

/// Reads the arguments of a new watch. Nothing with the reason in `problem`.
std::optional<WatchPlan> watch_plan(const JsonObject &arguments, std::string &problem);

} // namespace gubbins::remote
