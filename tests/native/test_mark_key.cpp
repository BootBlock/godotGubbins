// Pins which key marks a moment. The regressions each catches: a watch that takes a key of the game, one that replaces a key
// that the agent gave, and a press with other held keys that counts.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "modules/remote/logic/mark_key.h"

using namespace gubbins::remote;

namespace {

constexpr std::int64_t F9 = 109;
constexpr std::int64_t F11 = 111;
constexpr std::int64_t CTRL = 1 << 4;
constexpr std::int64_t SHIFT = 1 << 5;
constexpr std::int64_t CTRL_KEY = 201;
constexpr std::int64_t SHIFT_KEY = 202;
constexpr std::int64_t ALT_KEY = 203;

const std::array<MarkKey, 2> USUAL{ { { "F9", false, F9, 0, {} }, { "F11", false, F11, 0, {} } } };
const MarkKey CHORD{ "Ctrl+Shift+F9", false, F9, CTRL | SHIFT, { CTRL_KEY, SHIFT_KEY } };

/// An action that names `code` at `place` of its codes.
BoundInput action(const std::string &name, std::int64_t code, std::int64_t held = 0, std::size_t place = 0) {
	BoundInput bound{ "the action " + name, false, {}, held };
	bound.codes[place] = code;
	return bound;
}

std::string chosen(const std::vector<BoundInput> &bound, const std::optional<MarkKey> &given = {}, const std::optional<MarkKey> &of_project = {}) {
	const MarkChoice choice = choose_mark_key(given, of_project, USUAL, bound);
	CHECK(choice.key.has_value() == choice.problem.empty());
	return choice.key.has_value() ? choice.key->name : "";
}

std::string refused(const std::vector<BoundInput> &bound, const std::optional<MarkKey> &given = {}) {
	return choose_mark_key(given, {}, USUAL, bound).problem;
}

} // namespace

TEST_CASE("a watch takes the first key that no action has") {
	CHECK(chosen({}) == "F9");
	// By the code, the place, the key at the place, and the label.
	for (std::size_t place = 0; place < 4; ++place) {
		CHECK(chosen({ action("jump", F9, 0, place) }) == "F11");
	}
	// An action on Ctrl+F9 does not hear F9 alone.
	CHECK(chosen({ action("jump", F9, CTRL) }) == "F9");
	// A button of a gamepad has the numbers of keys too.
	BoundInput button = action("jump", F9);
	button.is_pad = true;
	CHECK(chosen({ button }) == "F9");
}

TEST_CASE("the key of the project comes before the list, where it is free") {
	CHECK(chosen({}, {}, CHORD) == "Ctrl+Shift+F9");
	CHECK(chosen({ action("jump", F9) }, {}, CHORD) == "F11");
	CHECK(chosen({}, USUAL[1], CHORD) == "F11");
}

TEST_CASE("a given key is taken or refused, and never replaced") {
	CHECK(chosen({ action("jump", F9, CTRL) }, USUAL[0]) == "F9");
	// The engine gives Ctrl+Shift+F9 to an action on F9, and to one on Ctrl+F9.
	for (const std::int64_t held : { std::int64_t{ 0 }, CTRL }) {
		const std::string problem = refused({ action("jump", F9, held) }, CHORD);
		CHECK(problem.find("Ctrl+Shift+F9 also reaches the action jump") != std::string::npos);
		CHECK(problem.find(held == 0 ? "Free keys are F11." : "Free keys are F9, F11.") != std::string::npos);
	}
}

TEST_CASE("a key with others held is not free where an action waits for one of those") {
	// The person presses Shift first, so the player would run.
	CHECK(refused({ action("run", SHIFT_KEY) }, CHORD).find("Ctrl+Shift+F9 also reaches the action run") != std::string::npos);
	CHECK(chosen({ action("run", SHIFT_KEY) }) == "F9");
	CHECK(chosen({ action("peek", ALT_KEY) }, CHORD) == "Ctrl+Shift+F9");
}

TEST_CASE("without a free key the answer names who has each") {
	const std::string problem = refused({ action("jump", F9), action("map", F11) });
	CHECK(problem.find("F9 (the action jump), F11 (the action map)") != std::string::npos);
	CHECK(problem.find("`key`") != std::string::npos);
}

TEST_CASE("only the same held keys mark") {
	CHECK(USUAL[0].is_pressed(false, F9, 0));
	CHECK_FALSE(USUAL[0].is_pressed(false, F9, CTRL));
	CHECK_FALSE(CHORD.is_pressed(false, F9, 0));
	CHECK(CHORD.is_pressed(false, F9, CTRL | SHIFT));
	CHECK_FALSE(USUAL[0].is_pressed(true, F9, 0));
}

TEST_CASE("the first button of a gamepad has the number 0 and counts") {
	const MarkKey first{ "A", true, 0, 0, {} };
	BoundInput button{ "the action jump", true, { 0, 0, 0, 0 }, 0 };
	CHECK(button.hears(first));
	button.codes.fill(3);
	CHECK_FALSE(button.hears(first));
}
