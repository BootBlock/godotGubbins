// Pins how the scene tree is searched and written for an agent. The regressions each catches: a pattern that misses a node
// or finds one that does not fit, a search that takes a class for a name, a secret that is shown, and a tree whose lines
// do not show what is under what.
#include <doctest/doctest.h>

#include "modules/remote/logic/node_text.h"

using namespace gubbins::remote;

TEST_CASE("a name fits a pattern as a whole, with stars and question marks") {
	CHECK(fits_pattern("Player", "player"));
	CHECK_FALSE(fits_pattern("Player2", "Player"));
	CHECK_FALSE(fits_pattern("Player", "Player2"));
	CHECK(fits_pattern("Enemy12", "enemy*"));
	CHECK(fits_pattern("BigEnemy12", "*enemy*"));
	CHECK(fits_pattern("aXbXc", "*xc"));
	CHECK(fits_pattern("aab", "*ab"));
	CHECK_FALSE(fits_pattern("aXbXd", "*x*c"));
	CHECK(fits_pattern("Enemy1", "Enemy?"));
	CHECK_FALSE(fits_pattern("Enemy", "Enemy?"));
	CHECK(fits_pattern("", "*"));
	CHECK_FALSE(fits_pattern("", "?"));
	// One character of two bytes is one question mark.
	CHECK(fits_pattern("Caf\xC3\xA9", "Caf?"));
	CHECK_FALSE(fits_pattern("Caf\xC3\xA9", "Caf??"));
}

TEST_CASE("a search says what it looks for") {
	const auto by = [](const char *text) { return read_search(text).value().by; };
	CHECK(by("Player*") == NodeSearch::By::NAME);
	CHECK(by("class:Area3D") == NodeSearch::By::CLASS);
	CHECK(by("group:enemies") == NodeSearch::By::GROUP);
	CHECK(read_search("group:enemies").value().what == "enemies");
	CHECK_FALSE(read_search("class:").has_value());
	CHECK_FALSE(read_search("").has_value());
}

TEST_CASE("a name that says secret hides its value") {
	for (const char *name : { "password", "db_Password", "API_KEY", "auth_token", "client_secret" }) {
		CHECK_MESSAGE(is_secret_name(name), name);
	}
	for (const char *name : { "position", "key", "keyboard", "passes" }) {
		CHECK_FALSE_MESSAGE(is_secret_name(name), name);
	}
}

TEST_CASE("each node has its line, further in than its parent's") {
	NodeLines lines;
	CHECK(lines.text().empty());
	const std::size_t plain = lines.kind("(Node3D)");
	const std::size_t player = lines.kind("(CharacterBody3D) res://player.gd");
	CHECK(lines.kind("(Node3D)") == plain);
	lines.add("Main", plain, 0, 1);
	lines.add("Player", player, 1, 2);
	lines.add("Hand", plain, 2, 0);
	CHECK(lines.size() == 3);
	CHECK(lines.text() == "Main (Node3D), 1 child\n  Player (CharacterBody3D) res://player.gd, 2 children\n    Hand (Node3D)");
}
