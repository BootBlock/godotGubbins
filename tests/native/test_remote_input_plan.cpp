// Pins when an input goes down and up. The regressions each catches: a press that a node in `_process` never sees, a key
// that stays down after its call, two presses of one key that the game takes for one, and an input that is sent although
// the one before it could not be.
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "modules/remote/logic/input_plan.h"

using namespace gubbins::remote;
using State = InputPlan::State;
using Numbers = std::vector<std::size_t>;

namespace {

/// The steps in which entry 0 is down, and all steps, where `steps_a_frame` physics steps come before each process frame.
struct Ran {
	std::int64_t down = 0;
	std::int64_t all = 0;
};
Ran run(std::vector<InputPlan::Entry> entries, std::int64_t steps_a_frame) {
	InputPlan plan(std::move(entries));
	Ran ran;
	for (; ran.all < 1'000 && !plan.is_over(ran.all / steps_a_frame); ++ran.all) {
		plan.begin_step(ran.all / steps_a_frame);
		ran.down += plan.progress()[0].state == State::DOWN ? 1 : 0;
	}
	return ran;
}

} // namespace

TEST_CASE("an input is down for its steps, and the call sees its release") {
	const Ran one = run({ { 1 } }, 1);
	CHECK(one.down == 1);
	CHECK(one.all == 1 + InputPlan::STEPS_AFTER);
	const Ran many = run({ { 30 } }, 1);
	CHECK(many.down == 30);
	CHECK(many.all == 30 + InputPlan::STEPS_AFTER);
}

TEST_CASE("at a low frame rate, an input stays down until a process frame saw it, and so does its release") {
	// 8 physics steps, then a process frame.
	const Ran ran = run({ { 1 } }, 8);
	CHECK(ran.down == 8);
	CHECK(ran.all == 16);
}

TEST_CASE("entries follow each other, and those with the one before begin together") {
	InputPlan plan({ { 3, false, { "run" } }, { 1, true, { "jump" } }, { 1, false, { "fire" } } });
	InputPlan::Turn turn = plan.begin_step(0);
	CHECK(turn.down == Numbers{ 0, 1 });
	turn = plan.begin_step(1);
	CHECK(turn.up == Numbers{ 1 });
	CHECK(turn.down.empty());
	CHECK(plan.begin_step(2).up.empty());
	turn = plan.begin_step(3);
	CHECK(turn.up == Numbers{ 0 });
	CHECK(turn.down == Numbers{ 2 });
	CHECK(plan.progress()[0].ran == 3);
	CHECK(plan.progress()[1].ran == 1);
}

TEST_CASE("an input that comes twice is up for a step between, also under another key") {
	InputPlan plan({ { 1, false, { "ctrl", "a" } }, { 1, false, { "ctrl", "s" } } });
	plan.begin_step(0);
	InputPlan::Turn turn = plan.begin_step(1);
	CHECK(turn.up == Numbers{ 0 });
	CHECK(turn.down.empty());
	// No process frame came since the release.
	CHECK(plan.begin_step(1).down.empty());
	CHECK(plan.begin_step(2).down == Numbers{ 1 });
}

TEST_CASE("a wait takes its steps exactly, and the next entry begins after them") {
	for (const std::int64_t steps_a_frame : { 1, 8 }) {
		CHECK(run({ { 30, false, {}, true } }, steps_a_frame).all == 30);
	}
	InputPlan plan({ { 1, false, { "jump" } }, { 3, false, {}, true }, { 1, false, { "jump" } } });
	CHECK(plan.begin_step(0).down == Numbers{ 0 });
	InputPlan::Turn turn = plan.begin_step(1);
	CHECK(turn.up == Numbers{ 0 });
	CHECK(turn.down.empty());
	CHECK(plan.begin_step(2).down.empty());
	CHECK(plan.begin_step(3).down.empty());
	CHECK(plan.progress()[1].state == State::UP);
	CHECK(plan.progress()[1].ran == 3);
	CHECK(plan.begin_step(4).down == Numbers{ 2 });

	InputPlan cut({ { 5, false, {}, true }, { 1 } });
	cut.begin_step(0);
	cut.begin_step(1);
	CHECK(cut.cut() == Numbers{ 0 });
	CHECK(cut.progress()[0].ran == 2);
}

TEST_CASE("nothing follows an input that could not begin, and what is down still goes up") {
	InputPlan plan({ { 2 }, { 1, true }, { 1, true }, { 1 } });
	CHECK(plan.begin_step(0).down == Numbers{ 0, 1, 2 });
	plan.refuse(1);
	CHECK(plan.progress()[1].state == State::REFUSED);
	CHECK(plan.progress()[2].state == State::WAITS);
	CHECK_FALSE(plan.is_over(1));
	CHECK(plan.begin_step(1).up.empty());
	const InputPlan::Turn turn = plan.begin_step(2);
	CHECK(turn.up == Numbers{ 0 });
	CHECK(turn.down.empty());
	CHECK(plan.progress()[3].state == State::WAITS);

	InputPlan nothing({ { 1 }, { 1 } });
	nothing.begin_step(0);
	nothing.refuse(0);
	CHECK(nothing.is_over(1));
}

TEST_CASE("a cut names all that is down, and nothing begins after it") {
	InputPlan plan({ { 5 }, { 1, true }, { 5, true }, { 1 } });
	plan.begin_step(0);
	plan.begin_step(1);
	CHECK(plan.cut() == Numbers{ 0, 2 });
	CHECK(plan.progress()[0].state == State::CUT);
	CHECK(plan.progress()[0].ran == 2);
	CHECK(plan.progress()[1].state == State::UP);
	CHECK(plan.cut().empty());
	const InputPlan::Turn turn = plan.begin_step(2);
	CHECK(turn.up.empty());
	CHECK(turn.down.empty());
}

TEST_CASE("a chord names its key and what is held for it") {
	const std::optional<KeyChord> chord = read_chord("Ctrl+shift+S");
	REQUIRE(chord.has_value());
	CHECK(chord->ctrl);
	CHECK(chord->shift);
	CHECK_FALSE(chord->alt);
	CHECK(chord->key == "S");
	CHECK(read_chord("Shift")->key == "Shift");
	CHECK_FALSE(read_chord("").has_value());
	CHECK_FALSE(read_chord("Ctrl+").has_value());
	CHECK_FALSE(read_chord("A+B").has_value());
}

TEST_CASE("the nearest names come first") {
	CHECK(nearest_names("Jmup", { "ui_accept", "jump", "fire" }, 1) == std::vector<std::string>{ "jump" });
	CHECK(nearest_names("jump", { "duck", "player_jump" }, 5) == std::vector<std::string>{ "player_jump", "duck" });
	CHECK(nearest_names("a", {}, 5).empty());
}
