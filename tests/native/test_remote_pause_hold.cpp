// Pins an agent's hold on the pause of a game. The regressions each catches: a menu that the game opened in a step and that
// the next frame or the resume lets run on, a pause that waits for the end of a long step, a step that says more than it
// ran, and a state that says "agent" for a game that runs.
#include <doctest/doctest.h>

#include <memory>

#include "modules/remote/logic/pause_hold.h"

using namespace gubbins::remote;

TEST_CASE("a hold pauses the game, and gives back what the game had") {
	for (const bool own : { false, true }) {
		PauseHold hold;
		CHECK(hold.paused_by(own) == (own ? PausedBy::GAME : PausedBy::NOBODY));
		hold.take(own);
		CHECK(hold.paused_by(true) == PausedBy::AGENT);
		// A second pause does not take the first one for the game's own.
		hold.take(true);
		CHECK(hold.give_back(true));
		CHECK(hold.own() == own);
		CHECK_FALSE(hold.give_back(own));
		CHECK(hold.own() == own);
	}
}

TEST_CASE("a step runs its frames and pauses before the next one") {
	PauseHold hold;
	hold.take(false);
	const std::shared_ptr<const PauseHold::Step> step = hold.begin_step(true, 2);
	CHECK_FALSE(hold.next_frame(true));
	CHECK(hold.paused_by(false) == PausedBy::NOBODY);
	CHECK_FALSE(hold.next_frame(false));
	CHECK_FALSE(step->is_over);
	CHECK(hold.next_frame(false));
	CHECK(step->is_over);
	CHECK(step->ran == 2);
	CHECK_FALSE(hold.is_stepping());
	CHECK(hold.give_back(true));
	CHECK_FALSE(hold.own());
}

TEST_CASE("a step can keep the game's own pause, and sees the menu that ends it") {
	PauseHold hold;
	hold.take(true);
	hold.begin_step(true, 3, PauseHold::OwnPause::KEPT);
	CHECK(hold.next_frame(true));
	// The menu let the game go on.
	CHECK_FALSE(hold.next_frame(false));
	CHECK_FALSE(hold.next_frame(false));
	CHECK(hold.next_frame(false));
	CHECK(hold.give_back(true));
	CHECK_FALSE(hold.own());
	// The next step has its own choice.
	hold.take(true);
	hold.begin_step(true, 1);
	CHECK_FALSE(hold.next_frame(true));
}

TEST_CASE("a step that is finished early pauses before the next frame") {
	PauseHold hold;
	hold.take(false);
	const std::shared_ptr<const PauseHold::Step> step = hold.begin_step(true, 100);
	CHECK_FALSE(hold.next_frame(true));
	hold.finish_step();
	CHECK(hold.next_frame(false));
	CHECK(step->is_over);
	CHECK(step->ran == 1);
	CHECK(hold.give_back(true));
	CHECK_FALSE(hold.own());
}

TEST_CASE("a pause that the game sets in a step stays, and so does its end") {
	PauseHold hold;
	hold.take(false);
	hold.begin_step(true, 3);
	CHECK_FALSE(hold.next_frame(true));
	// The game opened its menu in that frame.
	CHECK(hold.next_frame(true));
	CHECK(hold.next_frame(true));
	CHECK(hold.next_frame(true));
	CHECK(hold.give_back(true));
	CHECK(hold.own());

	hold.take(true);
	hold.begin_step(true, 2);
	CHECK_FALSE(hold.next_frame(true));
	CHECK(hold.next_frame(true));
	// And it closed the menu in this one.
	CHECK(hold.next_frame(false));
	CHECK(hold.give_back(true));
	CHECK_FALSE(hold.own());
}

TEST_CASE("a pause ends a step at once, and the step says how far it came") {
	PauseHold hold;
	hold.take(false);
	const std::shared_ptr<const PauseHold::Step> step = hold.begin_step(true, 600);
	CHECK_FALSE(hold.next_frame(true));
	CHECK_FALSE(hold.next_frame(false));
	hold.take(false);
	CHECK(step->is_over);
	CHECK(step->ran == 2);
	CHECK_FALSE(hold.is_stepping());
	CHECK(hold.give_back(true));
	CHECK_FALSE(hold.own());
}

TEST_CASE("a game that lets itself run again is no longer held") {
	PauseHold hold;
	hold.take(true);
	CHECK(hold.paused_by(false) == PausedBy::NOBODY);
	CHECK_FALSE(hold.give_back(false));
	CHECK_FALSE(hold.own());
}
