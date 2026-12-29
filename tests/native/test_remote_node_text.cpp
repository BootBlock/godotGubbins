// Pins how the scene tree is searched and written for an agent. The regressions each catches: a pattern that misses a node
// or finds one that does not fit, a search that takes a class for a name, and a tree whose lines do not show
// what is under what.
#include <doctest/doctest.h>

#include "core/logic/redactor.h"
#include "modules/remote/logic/node_text.h"
#include "secret_texts.h"

using namespace gubbins;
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

TEST_CASE("a string of the game passes the redactor before it is cut and escaped") {
	logic::RedactionInputs inputs;
	inputs.user_names = { "marigold", "Mary Smith" };
	const logic::Redactor redactor(inputs);
	const auto finished = [&redactor](const std::string &text, bool is_cut = false) {
		return finish_strings("a = " + marked_string(text, is_cut) + ", b = " + marked_string("two"), [&redactor](std::string &part, std::size_t unsure_bytes) {
			part = redactor.redact(part, unsure_bytes).text;
		});
	};
	CHECK(finished("one") == "a = \"one\", b = \"two\"");
	CHECK(finished("tab\tquote\" back\\ bell\x07 end\x0E") == "a = \"tab\\tquote\\\" back\\\\ bell\\x07 end\\x0e\", b = \"two\"");
	CHECK(finished("Hello\nmarigold").find("marigold") == std::string::npos);
	// It begins in the shown part and ends past it.
	const std::string key = "0123456789abcdef0123456789abcdef";
	const std::string cut = finished(std::string(SHOWN_CHARACTERS - 21, '.') + " " + key + std::string(200, '.'));
	CHECK(cut.find("0123456789") == std::string::npos);
	CHECK(cut.find("...\"..., b = ") != std::string::npos);
	// What the redactor made shorter still says that it is cut, and shows nothing of the value at the cut.
	const std::string path = "~/" + std::string(600, 'p') + "/save.dat ";
	CHECK(finished(path + "then " + key.substr(0, 20), true) == "a = \"<outside project>\"..., b = \"two\"");
	CHECK(finished(path + "one of marigo", true).find("marigo") == std::string::npos);
	CHECK(finished("{\"path\":\"~/" + std::string(747, 'p') + "\",\"id\":\"" + key.substr(1), true).find("123456789") == std::string::npos);
	for (const char *end : { "Mary Smith the", "Mary Smith", "Mary Smi", "Mary " }) {
		CHECK_MESSAGE(finished(path + end, true).find("Mary") == std::string::npos, end);
	}
	CHECK(finished(std::string(SHOWN_CHARACTERS - 10, '.') + "Mary Smith " + std::string(389, 'x'), true).find("Mary") == std::string::npos);
	CHECK(finished(std::string(SHOWN_CHARACTERS - 21, '.') + " " + key + std::string(388, '.'), true).find("0123456789") == std::string::npos);
	// A name inside the address is known at the cut, and the address no longer is.
	const std::string near = "~/" + std::string(773, 'p') + " jane.doe@marigold-studio";
	REQUIRE(near.size() == READ_CHARACTERS);
	CHECK(finished(near, true) == "a = \"<outside project>\"..., b = \"two\"");
	CHECK(finished(std::string(300, '.') + " " + near.substr(0, 470) + " joe-marigold-lap", true).find("joe") == std::string::npos);
	// The dot that makes it a home of the root user comes after the cut.
	std::string folders = "/root/";
	while (folders.size() < READ_CHARACTERS) {
		folders += "abc/";
	}
	CHECK(finished(folders.substr(0, READ_CHARACTERS), true) == "a = \"<outside project>\"..., b = \"two\"");
	const std::string at_a_dot = folders.substr(0, READ_CHARACTERS - 2) + "a.";
	CHECK(finished(at_a_dot, true) == "a = \"<outside project>\"..., b = \"two\"");
	// A cut string without a private value shows as much as another one, also with long words.
	const std::string words = "Error > " + std::string(396, 'x') + " " + std::string(395, 'y');
	CHECK(finished(words, true).starts_with("a = \"" + words.substr(0, SHOWN_CHARACTERS) + "\"..."));
	CHECK(finished(std::string(READ_CHARACTERS, 'x'), true).starts_with("a = \"" + std::string(SHOWN_CHARACTERS, 'x') + "\"..."));
	// A name with any control character hides nothing after it.
	CHECK(finish_strings("odd\x0E name\nnext", [](std::string &, std::size_t) {}) == "odd\x0E name\nnext");
	// Characters of two bytes stay whole.
	std::string accents;
	for (std::size_t index = 0; index <= SHOWN_CHARACTERS; ++index) {
		accents += "\xC3\xA9";
	}
	// Where the unsure end begins inside one, that one goes too.
	CHECK(finished("\xE2\x82\xAC" + std::string(READ_CHARACTERS - SHOWN_CHARACTERS - 1, 'x'), true) == "a = \"\"..., b = \"two\"");
	CHECK(finished(accents).starts_with("a = \"" + accents.substr(0, 2 * SHOWN_CHARACTERS) + "\"..."));
}

TEST_CASE("the hint of an enum names its values, and one without a number follows the one before it") {
	CHECK(enum_name("Stop,Pass,Ignore", 0) == "Stop");
	CHECK(enum_name("Stop,Pass,Ignore", 2) == "Ignore");
	CHECK(enum_name("Low:1,High:5,Highest", 5) == "High");
	CHECK(enum_name("Low:1,High:5,Highest", 6) == "Highest");
	CHECK(enum_name("Off:-1,On", 0) == "On");
	CHECK_FALSE(enum_name("Low:1,High:5", 0).has_value());
	CHECK_FALSE(enum_name("", 0).has_value());
	CHECK_FALSE(enum_name("Broken:x,On", 1).has_value());
}

TEST_CASE("each node has its line, further in than its parent's") {
	NodeLines lines;
	CHECK(lines.entries().ends.empty());
	const std::size_t plain = lines.kind("(Node3D)");
	const std::size_t player = lines.kind("(CharacterBody3D) res://player.gd");
	CHECK(lines.kind("(Node3D)") == plain);
	lines.add("Main", plain, 0, 1);
	lines.add("Player", player, 1, 2);
	lines.add("Hand", plain, 2, 0);
	CHECK(lines.size() == 3);
	CHECK(lines.entries().ends.size() == 3);
	CHECK(lines.entries().text == "Main (Node3D), 1 child\n  Player (CharacterBody3D) res://player.gd, 2 children\n    Hand (Node3D)");
}

TEST_CASE("no secret of a string leaves, cut or whole, and what stands between the strings passes the redactor too") {
	const logic::Redactor redactor({ {}, {}, { "marigold" }, {} });
	const auto clean = [&redactor](std::string &part, std::size_t unsure_bytes) { part = redactor.redact(part, unsure_bytes).text; };
	SecretTexts texts;
	for (int round = 0; round < SecretTexts::ROUNDS; ++round) {
		std::string text = texts.next();
		const bool is_cut = round % 2 == 0;
		if (is_cut) {
			text = (text + std::string(READ_CHARACTERS, 'x')).substr(0, READ_CHARACTERS);
		}
		const std::string done = finish_strings("  my_token_text = " + marked_string(text, is_cut) + ", b = <Node /root/marigold>", clean);
		REQUIRE_MESSAGE(!SecretTexts::shows(done), text);
		REQUIRE(done.ends_with(", b = <Node /root/<user>>"));
	}
	CHECK(finish_strings("  password = <secret>", clean) == "  password = <secret>");
}
