// Pins the count of printed messages and the sample of the places that print them. The regressions each catches: a
// sample that always meets the first message of a frame; a place given to messages of another span or another place; a
// place kept for a message printed after a `clear`; places that grow without end; and a message lost between threads.
#include <doctest/doctest.h>

#include <cstdint>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include "modules/diagnose/logic/log_tally.h"

using gubbins::diagnose::LogPlace;
using gubbins::diagnose::LogTally;

namespace {

/// A window past the end of every test but the window's own.
constexpr std::int64_t NO_END = INT64_MAX / 4;

/// Prints one message of `where` at `now`, and says whether its place was read.
bool print(LogTally &tally, std::int64_t now, const char *where) {
	const std::uint64_t chosen = tally.add(now);
	tally.place(chosen, where);
	return chosen != LogTally::NOT_CHOSEN;
}

double messages_of(const LogTally &tally, const std::string &where) {
	for (const LogPlace &place : tally.places(LogTally::MOST_PLACES + 1)) {
		if (place.where == where) {
			return place.messages;
		}
	}
	return 0.0;
}

} // namespace

TEST_CASE("a place that prints later in each frame has its share, and few places are read") {
	LogTally tally(NO_END);
	int read = 0;
	constexpr int FRAMES = 60000;
	for (int frame = 0; frame < FRAMES; ++frame) {
		const std::int64_t now = frame * 16'667LL;
		read += print(tally, now, "a.gd:1") ? 1 : 0;
		for (int message = 0; message < 3; ++message) {
			read += print(tally, now, "b.gd:2") ? 1 : 0;
		}
	}
	CHECK(tally.messages() == 4 * FRAMES);
	CHECK(messages_of(tally, "a.gd:1") == doctest::Approx(FRAMES).epsilon(0.05));
	CHECK(messages_of(tally, "b.gd:2") == doctest::Approx(3 * FRAMES).epsilon(0.05));
	CHECK(tally.places(1).size() == 1);
	CHECK(tally.places(1)[0].where == "b.gd:2");
	// Some 24 messages a span, so 1 + 1/2 + ... + 1/24 of them: 3.8 of 24.
	CHECK(read < 4 * FRAMES / 5);
}

TEST_CASE("the places take in every message, the span under way too") {
	LogTally tally;
	CHECK(tally.places(9).empty());
	CHECK(print(tally, 0, "a.gd:1"));
	CHECK(messages_of(tally, "a.gd:1") == 1.0);
	CHECK(print(tally, LogTally::SPAN_USEC, "b.gd:2"));
	CHECK(messages_of(tally, "a.gd:1") == 1.0);
	CHECK(messages_of(tally, "b.gd:2") == 1.0);
}

TEST_CASE("a place that comes late is not another message's") {
	LogTally tally;
	SUBCASE("a span later") {
		const std::uint64_t first = tally.add(0);
		const std::uint64_t second = tally.add(LogTally::SPAN_USEC);
		REQUIRE(second != LogTally::NOT_CHOSEN);
		tally.place(first, "late.gd:1");
		CHECK(messages_of(tally, "late.gd:1") == 0.0);
		tally.place(second, "b.gd:2");
		CHECK(messages_of(tally, "b.gd:2") == 1.0);
		CHECK(messages_of(tally, "") == 1.0);
	}
	SUBCASE("after a clear") {
		const std::uint64_t first = tally.add(0);
		tally.clear();
		CHECK(tally.messages() == 0);
		CHECK(tally.places(9).empty());
		tally.place(first, "late.gd:1");
		CHECK(tally.places(9).empty());
		tally.place(LogTally::NOT_CHOSEN, "none.gd:1");
		CHECK(tally.places(9).empty());
	}
}

TEST_CASE("past the most places, the rest have none") {
	LogTally tally(NO_END);
	constexpr int PRINTED = 1000;
	for (int message = 0; message < PRINTED; ++message) {
		print(tally, message * LogTally::SPAN_USEC, (std::to_string(message) + ".gd:1").c_str());
	}
	const std::vector<LogPlace> places = tally.places(PRINTED);
	CHECK(places.size() <= LogTally::MOST_PLACES + 1);
	CHECK(places.front().where.empty());
	CHECK(std::accumulate(places.begin(), places.end(), 0.0,
				  [](double sum, const LogPlace &place) { return sum + place.messages; }) == PRINTED);
}

TEST_CASE("each thread's messages count") {
	LogTally tally;
	constexpr int THREADS = 4;
	constexpr int EACH = 5000;
	std::vector<std::thread> threads;
	for (int index = 0; index < THREADS; ++index) {
		threads.emplace_back([&tally] {
			for (int message = 0; message < EACH; ++message) {
				print(tally, message * 100LL, "a.gd:1");
			}
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}
	CHECK(tally.messages() == THREADS * EACH);
}

TEST_CASE("a place that no longer prints is gone after two windows") {
	constexpr std::int64_t WINDOW = 10 * LogTally::SPAN_USEC;
	LogTally tally(WINDOW);
	const auto print_window = [&](std::int64_t window, const char *where) {
		for (std::int64_t span = 0; span < 10; ++span) {
			print(tally, WINDOW * window + span * LogTally::SPAN_USEC, where);
		}
	};
	print_window(1, "a.gd:1");
	print_window(2, "b.gd:2");
	CHECK(messages_of(tally, "a.gd:1") > 0.0);
	CHECK(messages_of(tally, "b.gd:2") == 10.0);
	print_window(3, "b.gd:2");
	print_window(4, "b.gd:2");
	CHECK(messages_of(tally, "a.gd:1") == 0.0);
	// After a quiet time, only what prints now.
	print_window(9, "c.gd:3");
	CHECK(messages_of(tally, "b.gd:2") == 0.0);
	CHECK(messages_of(tally, "c.gd:3") == 10.0);
	CHECK(tally.messages() == 50);
}
