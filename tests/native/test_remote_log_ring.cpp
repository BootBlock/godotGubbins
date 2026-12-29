// Pins the log of the link. The regressions each catches: a message lost or given twice between two reads; a repeat that
// fills the log; a ring that grows without limit; a text cut inside a character; output that hides the problems; a
// script error of a worker thread taken for a stop of the game.
#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <string_view>
#include <thread>

#include "core/logic/redactor.h"
#include "modules/remote/logic/log_ring.h"
#include "secret_texts.h"

using namespace gubbins::remote;

namespace {

LogEntry entry_of(const std::string &text, LogKind kind = LogKind::OUTPUT) {
	LogEntry entry;
	entry.text = text;
	entry.kind = kind;
	return entry;
}

constexpr std::size_t ALL = 1'000'000;
constexpr LogFilter EVERYTHING{ true, true, true };

} // namespace

TEST_CASE("pages of a log give each message once, in order") {
	LogRing ring;
	for (int index = 1; index <= 10; ++index) {
		ring.add(entry_of("message " + std::to_string(index)));
	}
	std::string all;
	std::int64_t after = 0;
	int pages = 0;
	for (bool more = true; more; ++pages) {
		const LogPage page = ring.read(after, 25, EVERYTHING);
		REQUIRE_FALSE(page.entries.empty());
		for (const LogEntry &entry : page.entries) {
			all += entry.text.substr(8) + " ";
		}
		CHECK(page.lost == 0);
		after = page.next;
		more = page.has_more;
	}
	CHECK(all == "1 2 3 4 5 6 7 8 9 10 ");
	CHECK(pages == 5);
	CHECK(ring.read(after, ALL, EVERYTHING).entries.empty());
	ring.add(entry_of("new"));
	const LogPage page = ring.read(after, ALL, EVERYTHING);
	REQUIRE(page.entries.size() == 1);
	CHECK(page.entries[0].text == "new");
	CHECK(page.next == 11);
}

TEST_CASE("the same message in a row is one entry with its count, and comes again when it is printed again") {
	LogRing ring;
	for (int index = 0; index < 5; ++index) {
		ring.add(entry_of("again", LogKind::WARNING));
	}
	ring.add(entry_of("again"));
	LogPage page = ring.read(0, ALL, EVERYTHING);
	REQUIRE(page.entries.size() == 2);
	CHECK(page.entries[0].count() == 5);
	CHECK(log_text(page.entries[0]) == "#5 warning (5 times): again");
	CHECK(log_text(page.entries[1]) == "#6 output: again");
	ring.add(entry_of("again"));
	page = ring.read(6, ALL, EVERYTHING);
	REQUIRE(page.entries.size() == 1);
	CHECK(page.entries[0].last == 7);
	CHECK(ring.counts().warnings == 5);
}

TEST_CASE("the ring keeps the last messages, in entries and in bytes, and says how many are lost") {
	LogRing ring;
	for (std::size_t index = 0; index < LogRing::MOST_ENTRIES + 10; ++index) {
		ring.add(entry_of(std::to_string(index)));
	}
	LogPage page = ring.read(0, ALL, EVERYTHING);
	CHECK(page.entries.size() == LogRing::MOST_ENTRIES);
	CHECK(page.lost == 10);
	CHECK(page.entries.front().text == "10");
	CHECK(ring.read(5, ALL, EVERYTHING).lost == 5);
	CHECK(ring.read(10, ALL, EVERYTHING).lost == 0);
	for (int index = 0; index < 200; ++index) {
		ring.add(entry_of(std::to_string(index) + std::string(LogRing::MOST_TEXT - 10, 'x')));
	}
	page = ring.read(0, LogRing::MOST_BYTES * 4, EVERYTHING);
	CHECK(page.entries.size() < 70);
	CHECK(page.entries.size() > 50);
}

TEST_CASE("a long text is cut between two characters, and says so") {
	LogRing ring;
	std::string text = "ab";
	while (text.size() < LogRing::MOST_TEXT + 100) {
		text += "\xE2\x82\xAC";
	}
	ring.add(entry_of(text));
	const LogEntry kept = ring.read(0, 1, EVERYTHING).entries.at(0);
	CHECK((kept.text.size() - 2) % 3 == 0);
	CHECK(kept.text.size() > LogRing::MOST_TEXT - 3);
	CHECK(log_text(kept).ends_with("\xE2\x82\xAC... (cut, " + std::to_string(text.size()) + " bytes in all)"));
}

TEST_CASE("a private value at the cut of a long text is taken out whole") {
	LogRing ring;
	const gubbins::logic::Redactor redactor({ {}, {}, { "marigold" }, {} });
	ring.clean_before_cut([&redactor](std::string_view text, std::size_t unsure_bytes) { return redactor.redact(text, unsure_bytes); });
	const std::string key = "0123456789abcdef0123456789abcdef";
	// From just before the cut to a whole one after it.
	for (std::size_t before = 0; before <= key.size() + 1; ++before) {
		ring.add(entry_of(std::string(LogRing::MOST_TEXT - before - 1, '.') + " " + key + std::string(4'000, '.')));
		const std::string kept = ring.read(static_cast<std::int64_t>(before), LogRing::MOST_BYTES, EVERYTHING).entries.back().text;
		CHECK_MESSAGE(kept.find('0') == std::string::npos, before);
		CHECK(kept.size() <= LogRing::MOST_TEXT);
	}
}

TEST_CASE("the ring asks for what is past its cut, and counts what it takes out") {
	LogRing ring;
	std::size_t unsure = 0;
	ring.clean_before_cut([&unsure](std::string_view text, std::size_t unsure_bytes) {
		unsure = unsure_bytes;
		return gubbins::logic::Redactor(gubbins::logic::RedactionInputs{}).redact(text, unsure_bytes);
	});
	ring.add(entry_of("password=swordfish " + std::string(2 * LogRing::MOST_TEXT, '.')));
	CHECK(unsure == 1'024);
	const auto page = ring.read(0, LogRing::MOST_BYTES, EVERYTHING);
	CHECK(page.redacted == 1);
	CHECK(log_text(page.entries.at(0)).starts_with("#1 output: password=[hidden: the rest of this entry after the word password]... (cut, "));
}

TEST_CASE("problems are read without the output between them, and its numbers are not asked again") {
	LogRing ring;
	ring.add(entry_of("a", LogKind::ENGINE_ERROR));
	ring.add(entry_of("noise"));
	ring.add(entry_of("b", LogKind::SHADER_ERROR));
	ring.add(entry_of("more noise"));
	const LogPage page = ring.read(0, ALL, LogFilter());
	REQUIRE(page.entries.size() == 2);
	CHECK(page.entries[1].text == "b");
	CHECK(page.next == 4);
	CHECK(ring.counts().errors == 2);
	CHECK(ring.counts().last == ring.read(0, 1'000'000, *log_filter({ "error", "warning", "output" })).next);
}

TEST_CASE("the ring knows how long ago the last message came, also one that it has already") {
	LogRing ring;
	CHECK_FALSE(ring.silence().has_value());
	ring.add(entry_of("one"));
	std::this_thread::sleep_for(std::chrono::milliseconds(60));
	REQUIRE(ring.silence().has_value());
	const auto before = *ring.silence();
	CHECK(before >= std::chrono::milliseconds(60));
	ring.add(entry_of("one"));
	CHECK(*ring.silence() < before);
}

TEST_CASE("only a last script error of the main thread can have stopped the game") {
	LogRing ring;
	CHECK_FALSE(ring.ends_with_main_script_error());
	LogEntry error = entry_of("bad", LogKind::SCRIPT_ERROR);
	error.on_main_thread = false;
	error.stack = "    f (res://a.gd:4)";
	ring.add(error);
	CHECK_FALSE(ring.ends_with_main_script_error());
	CHECK(log_text(error) == "#0 script error (other thread): bad\n    f (res://a.gd:4)");
	error.on_main_thread = true;
	ring.add(error);
	CHECK(ring.ends_with_main_script_error());
	// Another thread goes on while the debugger holds the main thread.
	LogEntry other = entry_of("still loading");
	other.on_main_thread = false;
	ring.add(other);
	CHECK(ring.ends_with_main_script_error());
	ring.add(entry_of("it goes on"));
	CHECK_FALSE(ring.ends_with_main_script_error());
	// Let go by the debugger, it need not print to go on. Its next silence has another reason.
	ring.add(error);
	ring.main_goes_on();
	CHECK_FALSE(ring.ends_with_main_script_error());
}

TEST_CASE("no secret of a message or a stack leaves a page, and none hides its neighbour") {
	SecretTexts texts;
	const gubbins::logic::Redactor redactor;
	for (int round = 0; round < SecretTexts::ROUNDS / 10; ++round) {
		LogRing ring;
		ring.add(entry_of("before"));
		LogEntry error = entry_of(texts.next(), LogKind::ENGINE_ERROR);
		error.stack = "at: ready (res://token.gd:7)\n" + texts.next();
		ring.add(error);
		ring.add(entry_of("Unexpected token: ["));
		ring.add(entry_of("after"));
		const std::string text = redactor.redact_each(log_entries(ring.read(0, LogRing::MOST_BYTES, EVERYTHING))).text;
		REQUIRE_MESSAGE(!SecretTexts::shows(text), text);
		REQUIRE(text.starts_with("#1 output: before\n\x1e#2 error: "));
		REQUIRE(text.find("\nat: ready (res://token.gd:7)\n") != std::string::npos);
		REQUIRE(text.ends_with("\n\x1e#4 output: after"));
	}
}

TEST_CASE("a crash of the main thread is known until that thread goes on") {
	LogRing ring;
	LogEntry crash = entry_of("CrashHandlerException: Program crashed with signal 4", LogKind::ENGINE_ERROR);
	crash.on_main_thread = false;
	ring.add(crash);
	CHECK_FALSE(ring.main_crashed());
	ring.add(entry_of("CrashHandlerException: Program crashed with signal 4", LogKind::OUTPUT));
	CHECK_FALSE(ring.main_crashed());
	crash.on_main_thread = true;
	ring.add(crash);
	// The rest of the report comes as messages of its own.
	ring.add(entry_of("Dumping the backtrace."));
	CHECK(ring.main_crashed());
	ring.main_goes_on();
	CHECK_FALSE(ring.main_crashed());
}
