// Pins what an agent reads of an experiment. The regressions each catches: a figure without a value told as 0, a difference that
// is not clear told as a cost or as no cost at all, a value that did not go back and is not named, and an end that hides its reason.
#include <doctest/doctest.h>

#include <string>

#include "modules/remote/logic/experiment_texts.h"

using namespace gubbins::remote;
using gubbins::logic::Interval;
using gubbins::logic::TurnCost;

namespace {

bool has(const std::string &text, const char *part) {
	CAPTURE(text);
	return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("a clear cost has its range, and its share only for the graphics card") {
	const TurnCost cost{ Interval{ 1.25, 1.1, 1.4 }, true, 5.0 };
	CHECK(cost_text(cost, TurnFigure::GRAPHICS_CARD) == "Graphics card: +1.250 ms a frame (95 % sure: +1.100 ms to +1.400 ms), 25 % more than the 5.000 ms without the change.");
	CHECK(cost_text(cost, TurnFigure::MAIN_THREAD) == "Main thread: +1.250 ms a frame (95 % sure: +1.100 ms to +1.400 ms).");
	CHECK(has(cost_text({ Interval{ -2.5, -2.6, -2.4 }, true, 5.0 }, TurnFigure::GRAPHICS_CARD), "50 % less than"));
}

TEST_CASE("a difference that is not clear says how large a cost it does not exclude") {
	const std::string text = cost_text({ Interval{ -0.0001, -0.05, 0.04 }, false, 5.0 }, TurnFigure::GRAPHICS_CARD);
	CHECK(has(text, "no clear difference, +0.000 ms a frame"));
	CHECK(has(text, "A cost up to 0.040 ms is not excluded."));
	CHECK(has(cost_text({ Interval{ -0.3, -0.5, -0.1 }, false, 5.0 }, TurnFigure::MAIN_THREAD), "up to 0.000 ms"));
}

TEST_CASE("a figure without a value is not measured, never 0") {
	const std::string text = cost_text({}, TurnFigure::GRAPHICS_CARD);
	CHECK(has(text, "not measured"));
	CHECK_FALSE(has(text, "0.000"));
}

TEST_CASE("the end names why it came, and each value that is not back") {
	ExperimentTold told;
	CHECK(experiment_text(told).text == "No experiment ran in this game.");
	told.state = ExperimentState::ENDED;
	told.changes = { "Sun:energy: 1.0 -> 2.0" };
	told.rows = { { "the change", {} } };
	told.problem = "The game ends.";
	std::string text = experiment_text(told).text;
	CHECK(has(text, "each value is back."));
	CHECK(has(text, "\nThe game ends.\n"));
	CHECK_FALSE(has(text, "Cost of"));
	told.not_back = { "Sun:energy is gone." };
	text = experiment_text(told).text;
	CHECK(has(text, "Not each value is back:\n  Sun:energy is gone."));
	CHECK_FALSE(has(text, "each value is back.\n"));
}

TEST_CASE("a value that nobody can check is no value that stayed changed") {
	ExperimentTold told;
	told.state = ExperimentState::ENDED;
	told.unchecked = { "wind was set to the value for the end." };
	const std::string text = experiment_text(told).text;
	CHECK(has(text, "each value that can be read is back.\nNot checked:\n  wind was set"));
	CHECK_FALSE(has(text, "Not each value is back"));
}

TEST_CASE("a measurement on a graphics card says what other programs used of it, or that it is not known") {
	ExperimentTold told;
	told.state = ExperimentState::ENDED;
	told.rows = { { "the change", { TurnCost{}, TurnCost{} } } };
	CHECK_FALSE(has(experiment_text(told).text, "other programs")); // nothing was drawn
	told.card = "A card";
	CHECK(has(experiment_text(told).text, ", on A card.\n"));
	CHECK(has(experiment_text(told).text, "\nHow much other programs used the graphics card then: not known."));
	told.others = CardLoad{ 3.4, 41.6 };
	CHECK(has(experiment_text(told).text, "3 % on average, and up to 42 % in one second."));
	CHECK_FALSE(has(experiment_text(told).text, "The card was busy"));
	told.others = CardLoad{ 41.6, 97.0 };
	CHECK(has(experiment_text(told).text, "up to 97 % in one second. The card was busy, so its times here are less exact."));
}

TEST_CASE("a renderer whose time of the card holds waits says how much work they can hide") {
	ExperimentTold told;
	told.state = ExperimentState::ENDED;
	told.card = "A card";
	told.rows = { { "the change", { TurnCost{ Interval{ 0.817, 0.617, 2.644 }, true, 0.478 }, TurnCost{} } } };
	CHECK_FALSE(has(experiment_text(told).text, "hide work"));
	told.waits_hide_work = true;
	CHECK(has(experiment_text(told).text, "The real cost can be higher, by up to 0.478 ms."));
}

TEST_CASE("the line for every answer counts the changes") {
	CHECK(experiment_line(1, { 12 }, false) == "1 value is changed by an experiment, 12 s left.");
	CHECK(experiment_line(3, { 7 }, true) == "3 values are changed by an experiment, in turns with the game's own, 7 s left.");
}

TEST_CASE("a measurement whose pace is not known says only when it ends at the latest") {
	CHECK(experiment_line(1, { 300, true }, true) == "1 value is changed by an experiment, in turns with the game's own, at most 300 s left.");
	ExperimentTold told;
	told.state = ExperimentState::MEASURES;
	told.left = { 300, true };
	CHECK(has(experiment_text(told).text, "The measurement runs, for at most 300 s more."));
	told.left = { 7 };
	CHECK(has(experiment_text(told).text, "The measurement runs, for about 7 s more."));
}

TEST_CASE("the times of an Intel card are not told as sure") {
	ExperimentTold told;
	told.state = ExperimentState::ENDED;
	told.card = "Intel(R) UHD Graphics 770";
	told.rows = { { "the change", { TurnCost{}, TurnCost{} } } };
	CHECK_FALSE(has(experiment_text(told).text, "can be false")); // the card has no time
	told.rows = { { "the change", { TurnCost{ Interval{ 8.6, 8.5, 8.7 }, true, 0.2 }, TurnCost{} } } };
	CHECK(has(experiment_text(told).text, "one of these two times can be false."));
	told.card = "NVIDIA GeForce RTX 4090";
	CHECK_FALSE(has(experiment_text(told).text, "can be false"));
}

TEST_CASE("an effect costs what turning it off saves") {
	const TurnCost saved{ Interval{ -1.25, -1.4, -1.1 }, true, 5.0 };
	CHECK(effect_cost_text(saved, TurnFigure::GRAPHICS_CARD) == "Graphics card: +1.250 ms a frame (95 % sure: +1.100 ms to +1.400 ms), 25 % of the 5.000 ms of the whole game.");
	const std::string slower = effect_cost_text({ Interval{ 2.0, 1.9, 2.1 }, true, 5.0 }, TurnFigure::GRAPHICS_CARD);
	CHECK(has(slower, "-2.000 ms a frame"));
	CHECK(has(slower, "slower without it"));
	CHECK(has(effect_cost_text({ Interval{ -0.01, -0.05, 0.04 }, false, 5.0 }, TurnFigure::GRAPHICS_CARD), "no clear cost, +0.010 ms a frame"));
	CHECK(has(effect_cost_text({ Interval{ -0.01, -0.05, 0.04 }, false, 5.0 }, TurnFigure::GRAPHICS_CARD), "A cost up to 0.050 ms is not excluded."));
	CHECK(has(effect_cost_text({}, TurnFigure::GRAPHICS_CARD), "not measured"));
}

TEST_CASE("the table of the effects has the most expensive one first, and the one without a value last with its reason") {
	ExperimentTold told;
	told.state = ExperimentState::ENDED;
	told.are_effects = true;
	told.stood_still = true;
	told.rows = { { "Fog", {}, "Not measured: the game writes it." },
		{ "Glow", { { Interval{ -0.5, -0.6, -0.4 }, true, 5.0 }, {} }, {} },
		{ "Shadows", { { Interval{ -2.0, -2.1, -1.9 }, true, 5.0 }, {} }, {} } };
	told.left_out = { "Off, or not in use in this view: ssil." };
	const std::string text = experiment_text(told).text;
	const std::size_t shadows = text.find("Shadows:");
	const std::size_t glow = text.find("Glow:");
	const std::size_t fog = text.find("Fog:");
	CHECK(shadows < glow);
	CHECK(glow < fog);
	CHECK(fog != std::string::npos);
	CHECK(has(text, "the game writes it"));
	CHECK(has(text, "ssil"));
	CHECK(has(text, "stood still"));
}
