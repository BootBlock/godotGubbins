#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/logic/redactor.h"
#include "core/logic/turn_meter.h"

namespace gubbins::remote {

/// What an experiment measures in each frame, in the order of its costs.
enum class TurnFigure : std::uint8_t { GRAPHICS_CARD, MAIN_THREAD, COUNT };
inline constexpr auto TURN_FIGURES = static_cast<std::size_t>(TurnFigure::COUNT);

enum class ExperimentState : std::uint8_t {
	NONE,
	KEEPS, ///< The game has the changed values until the time is over.
	MEASURES, ///< It has them in turns with its own.
	ENDED, ///< It has its own again.
};

/// What the other programs put on the graphics card during a measurement, in percent.
struct CardLoad {
	double mean = 0.0;
	double most = 0.0;
};

/// How long an experiment still runs.
struct TimeLeft {
	enum class Kind : std::uint8_t {
		EXACT,
		EXPECTED, ///< At the pace of the frames until now.
		MOST, ///< It is over then at the latest: the pace is not known yet, or the measurement needs more than its time.
	};
	std::int64_t s = 0;
	Kind kind = Kind::EXACT;
};

/// What the main thread tells of the last experiment, as plain values.
struct ExperimentTold {
	struct Row {
		std::string name;
		/// By figure. Empty without a measurement that came to its end.
		std::vector<logic::TurnCost> costs{};
		/// Why it has none where the others have, or empty.
		std::string problem{};
	};

	ExperimentState state = ExperimentState::NONE;
	/// Another agent began it.
	bool is_foreign = false;
	bool measures = false;
	/// Each row turns an effect off. What the change saves is then what the effect costs.
	bool are_effects = false;
	/// The effects that are not measured, a line each.
	std::vector<std::string> left_out;
	/// Whether the game was paused in the whole measurement.
	bool stood_still = false;
	TimeLeft left;
	/// A line for each change, with its strings of the game marked.
	std::vector<std::string> changes;
	/// What the agent must know of them besides their values, a line each.
	std::vector<std::string> notes;
	std::vector<Row> rows;
	/// Why it ended early, or empty.
	std::string problem;
	/// What did not go back to the value that the game had, a line each.
	std::vector<std::string> not_back;
	/// What has the value for the end, but tells nobody whether it took it, a line each.
	std::vector<std::string> unchecked;
	/// The graphics card that drew the game, or empty where it draws nothing.
	std::string card;
	/// Whether the time of the card also holds waits for the processor, as in the Compatibility renderer. OpenGL times from
	/// the first command to the end of the last, so work that fits into those waits does not show.
	bool waits_hide_work = false;
	/// Empty where no counter gave a value during the measurement.
	std::optional<CardLoad> others;
};

/// One line of it for the first line of every answer, and for the person at the game.
std::string experiment_line(std::size_t changes, TimeLeft left, bool measures);
/// "12 s", "about 12 s" or "at most 12 s".
std::string left_text(TimeLeft left);
/// The line of what `row` changes, where its values are too many to name.
std::string count_line(const std::string &row, std::size_t values);
/// The cost of a change in one figure.
std::string cost_text(const logic::TurnCost &cost, TurnFigure figure);
/// What the game pays for an effect, by `cost`, that of turning it off.
std::string effect_cost_text(const logic::TurnCost &cost, TurnFigure figure);
/// All of it.
logic::TextEntries experiment_text(const ExperimentTold &told);

} // namespace gubbins::remote
