#include <doctest/doctest.h>

#include <string>
#include <thread>
#include <vector>

#include "modules/remote/logic/log_matches.h"

using namespace gubbins::remote;

namespace {

LogEntry entry_of(LogKind kind, std::string text, std::string stack = {}) {
	LogEntry entry;
	entry.kind = kind;
	entry.text = std::move(text);
	entry.stack = std::move(stack);
	return entry;
}

} // namespace

TEST_CASE("a log watch takes messages by their text, their stack and how much they matter") {
	LogMatches matches;
	CHECK_FALSE(matches.has_watch());
	matches.add(1, "enemy", WatchSeverity::WARNING);
	matches.add(2, "", WatchSeverity::MOST);
	CHECK(matches.has_watch());
	matches.look(entry_of(LogKind::OUTPUT, "enemy spawned"));
	matches.look(entry_of(LogKind::WARNING, "enemy has no path"));
	matches.look(entry_of(LogKind::SCRIPT_ERROR, "Null instance", "    act (res://enemy.gd:12)"));
	std::vector<LogMatches::Match> came;
	matches.take(came);
	REQUIRE(came.size() == 3);
	CHECK(came[0].watch == 1);
	CHECK(came[0].text == "enemy has no path");
	CHECK(came[1].watch == 1);
	CHECK(came[2].watch == 2);
	matches.remove(1);
	matches.remove(2);
	CHECK_FALSE(matches.has_watch());
}

TEST_CASE("a flood of messages keeps its counts and its bound") {
	LogMatches matches;
	matches.add(1, "", WatchSeverity::LEAST);
	for (int line = 0; line < 1'000; ++line) {
		matches.look(entry_of(LogKind::OUTPUT, "the same line"));
	}
	std::vector<LogMatches::Match> came;
	matches.take(came);
	REQUIRE(came.size() == 1);
	CHECK(came[0].count == 1'000);

	// From four threads at once, each line another one.
	std::vector<std::thread> threads;
	for (int thread = 0; thread < 4; ++thread) {
		threads.emplace_back([&matches, thread] {
			for (int line = 0; line < 250; ++line) {
				matches.look(entry_of(LogKind::OUTPUT, std::to_string(thread * 1'000 + line)));
			}
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}
	matches.take(came);
	CHECK(came.size() == LogMatches::MOST_WAITING + 1);
	std::int64_t sum = 0;
	for (const LogMatches::Match &match : came) {
		sum += match.count;
	}
	CHECK(sum == 1'000);
}

TEST_CASE("a long message is cut at a whole character") {
	LogMatches matches;
	matches.add(1, "", WatchSeverity::LEAST);
	std::string text(READ_CHARACTERS - 1, 'a');
	text += "\xC3\xA9 and more";
	matches.look(entry_of(LogKind::OUTPUT, text));
	std::vector<LogMatches::Match> came;
	matches.take(came);
	REQUIRE(came.size() == 1);
	CHECK(came[0].is_cut);
	CHECK(came[0].text.size() == READ_CHARACTERS - 1);
}
