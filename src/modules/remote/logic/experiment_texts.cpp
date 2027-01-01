#include "modules/remote/logic/experiment_texts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gubbins::remote {

namespace {

constexpr std::array<const char *, TURN_FIGURES> NAMES{ "Graphics card", "Main thread" };

/// `value` with its sign where `is_signed`, in milliseconds. Small costs have a third decimal place.
std::string ms_text(double value, bool is_signed) {
	std::array<char, 32> text{};
	// No "-0.000": a cost that rounds to nothing has no direction.
	const double shown = std::abs(value) < 0.0005 ? 0.0 : value;
	std::snprintf(text.data(), text.size(), is_signed ? "%+.3f ms" : "%.3f ms", shown);
	return text.data();
}

std::string state_text(const ExperimentTold &told) {
	switch (told.state) {
		case ExperimentState::NONE:
			return "No experiment ran in this game.";
		case ExperimentState::KEEPS:
			return "The game has the changed values. It gets its own back in " + std::to_string(told.left_s) + " s.";
		case ExperimentState::MEASURES:
			return "The measurement runs, for about " + std::to_string(told.left_s) + " s more. The game has its own values and the changed ones in turns.";
		case ExperimentState::ENDED:
			break;
	}
	return told.not_back.empty() ? "The experiment is over, and each value is back." : "The experiment is over. Not each value is back:";
}

std::string percent_text(double percent) {
	return std::to_string(std::lround(percent)) + " %";
}

/// In percent of the card: above it, the work of other programs makes the times of a small change uneven.
constexpr double BUSY_CARD = 10.0;

std::string others_text(const std::optional<CardLoad> &others) {
	if (!others.has_value()) {
		return "How much other programs used the graphics card then: not known. `counter.gpu_load_others` had no value. It has one only on Windows, and not with two cards of one model.";
	}
	const std::string told = "Other programs, with Windows itself, used the graphics card then, and in the second before: " + percent_text(others->mean) + " on average, and up to " + percent_text(others->most) + " in one second.";
	return others->mean <= BUSY_CARD ? told : told + " The card was busy, so its times here are less exact. Measure again when it is quiet.";
}

/// How much more the card may have worked than the costs say, by the longest time without a change.
std::string hidden_text(const std::vector<ExperimentTold::Row> &rows) {
	double most_ms = 0.0;
	for (const ExperimentTold::Row &row : rows) {
		if (!row.costs.empty()) {
			most_ms = std::max(most_ms, row.costs[static_cast<std::size_t>(TurnFigure::GRAPHICS_CARD)].original);
		}
	}
	return "In the Compatibility renderer, the time of the graphics card also holds waits for the processor, and they can hide work. The real cost can be higher, by up to " +
			ms_text(most_ms, false) + ".";
}

} // namespace

std::string experiment_line(std::size_t changes, std::int64_t left_s, bool measures) {
	return std::to_string(changes) + (changes == 1 ? " value is" : " values are") + " changed by an experiment" + (measures ? ", in turns with the game's own" : "") + ", " +
			std::to_string(left_s) + " s left.";
}

std::string cost_text(const logic::TurnCost &cost, TurnFigure figure) {
	std::string text = std::string(NAMES[static_cast<std::size_t>(figure)]) + ": ";
	if (!cost.cost.has_value()) {
		return text + (figure == TurnFigure::GRAPHICS_CARD ? "not measured, because the renderer gave no new time of the card." : "not measured.");
	}
	const logic::Interval &found = *cost.cost;
	const std::string range = ms_text(found.estimate, true) + " a frame (95 % sure: " + ms_text(found.low, true) + " to " + ms_text(found.high, true) + ")";
	if (!cost.is_clear) {
		return text + "no clear difference, " + range + ". A cost up to " + ms_text(std::max(found.high, 0.0), false) + " is not excluded.";
	}
	text += range;
	// The main thread's part of a frame says little in percent: a held game runs none of its scripts.
	if (figure == TurnFigure::GRAPHICS_CARD && cost.original > 0.0) {
		text += ", " + std::to_string(std::lround(std::abs(found.estimate) / cost.original * 100.0)) + " % " + (found.estimate < 0.0 ? "less" : "more") + " than the " +
				ms_text(cost.original, false) + " without the change";
	}
	return text + ".";
}

logic::TextEntries experiment_text(const ExperimentTold &told) {
	logic::TextEntries text;
	text.add(state_text(told));
	for (const std::string &line : told.not_back) {
		text.add("\n  " + line);
	}
	if (told.state == ExperimentState::NONE) {
		return text;
	}
	if (told.is_foreign) {
		text.add("\nAnother agent began it.");
	}
	if (!told.problem.empty()) {
		text.add("\n" + told.problem);
	}
	text.add("\nChanges:");
	for (const std::string &line : told.changes) {
		text.add("\n  " + line);
	}
	bool has_costs = false;
	for (const ExperimentTold::Row &row : told.rows) {
		if (row.costs.empty()) {
			continue;
		}
		has_costs = true;
		text.add("\nCost of " + row.name + ":");
		for (std::size_t figure = 0; figure < row.costs.size(); ++figure) {
			text.add("\n  " + cost_text(row.costs[figure], static_cast<TurnFigure>(figure)));
		}
	}
	if (has_costs) {
		text.add("\nMeasured in turns with the game's own values, without vertical sync and frame cap" + (told.card.empty() ? std::string(".") : ", on " + told.card + "."));
		if (!told.card.empty()) {
			if (told.waits_hide_work) {
				text.add("\n" + hidden_text(told.rows));
			}
			text.add("\n" + others_text(told.others));
		}
	}
	if (told.state == ExperimentState::ENDED) {
		text.add("\nOnly values went back. What the game did because of them (a sound, a hit, a save) stays.");
	}
	return text;
}

} // namespace gubbins::remote
