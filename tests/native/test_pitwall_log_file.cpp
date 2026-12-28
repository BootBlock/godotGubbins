// Pins how the log of an ended game is read. The regressions each catches: an error without its stack or its second
// line, output taken for an error, a crash that is not reported, the log of a later game shown for an earlier one, and an
// output file that grows without end or loses its last lines when it is cut.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "modules/remote/logic/log_ring.h"
#include "modules/remote/platform/system.h"
#include "pitwall/log_file.h"
#include "remote_support.h"
#include "secret_texts.h"

using namespace gubbins::pitwall;
using namespace gubbins::remote;

namespace {

constexpr LogFilter EVERYTHING{ true, true, true };

std::vector<LogEntry> entries_of(const std::string &text, const LogFilter &filter = EVERYTHING) {
	LogRing ring;
	read_log(text, filter, ring, gubbins::logic::Redactor());
	return ring.read(0, LogRing::MOST_BYTES, EVERYTHING).entries;
}

struct TestFolder {
	const std::string path = private_subfolder(test_folder(), test_name());
	~TestFolder() {
		std::error_code ignored;
		std::filesystem::remove_all(path, ignored);
	}
	std::string file(const std::string &name, const std::string &text) const {
		REQUIRE(write_private_file(path + "/" + name, text));
		return path + "/" + name;
	}
};

const std::string LOG = "Godot Engine v4.8\r\n"
						"SCRIPT ERROR: Out of bounds get index '3'\r\n"
						"          at: _plant (res://game.gd:71)\r\n"
						"          GDScript backtrace (most recent call first):\r\n"
						"              [0] _plant (res://game.gd:71)\r\n"
						"              [1] _ready (res://game.gd:30)\r\n"
						"hello\r\n"
						"\r\n"
						"WARNING: two\n"
						"lines\n"
						"     at: push_warning (core/variant/variant_utility.cpp:1034)\n"
						"ERROR: no place\n"
						"ERROR: again\n"
						"   at: f (a.cpp:1)\n"
						"   indented output after an error is its own\n"
						"last\n";

} // namespace

TEST_CASE("the messages of a log file are those that the game gave") {
	const auto entries = entries_of(LOG);
	REQUIRE(entries.size() == 8);
	CHECK(entries[0].text == "Godot Engine v4.8");
	CHECK(entries[1].kind == LogKind::SCRIPT_ERROR);
	CHECK(entries[1].text == "Out of bounds get index '3'\n          at: _plant (res://game.gd:71)");
	CHECK(entries[1].stack.find("[1] _ready (res://game.gd:30)") != std::string::npos);
	CHECK(entries[1].stack.find("hello") == std::string::npos);
	CHECK(entries[2].text == "hello");
	CHECK(entries[3].kind == LogKind::WARNING);
	CHECK(entries[3].text.starts_with("two\nlines\n"));
	CHECK(entries[4].text == "no place");
	CHECK(entries[5].text == "again\n   at: f (a.cpp:1)");
	CHECK(entries[6].text.ends_with("is its own"));
	CHECK(entries[7].text == "last");
	CHECK(entries_of(LOG, LogFilter()).size() == 4);
}

TEST_CASE("a crash is one error with what the engine wrote of it") {
	const auto entries = entries_of("before\n"
									"================================================================\n"
									"handle_crash: Program crashed with signal 11\n"
									"Engine version: Godot Engine v4.8\n"
									"[1] /lib/libc.so.6(+0x45330)\n"
									"-- END OF C++ BACKTRACE --\n"
									"================================================================\n"
									"after\n",
			LogFilter());
	REQUIRE(entries.size() == 1);
	CHECK(entries[0].text == "handle_crash: Program crashed with signal 11");
	CHECK(entries[0].stack.find("[1] <outside project>") != std::string::npos);
	CHECK(entries[0].stack.find("after") == std::string::npos);
	// Windows writes no line of its own after the end.
	const auto ends = entries_of("CrashHandlerException: Program crashed\n[0] main\n-- END OF C++ BACKTRACE --\nafter\n");
	REQUIRE(ends.size() == 2);
	CHECK(ends[1].text == "after");
	const auto scripts = entries_of("CrashHandlerException: Program crashed\n-- END OF C++ BACKTRACE --\n================\n"
									"GDScript backtrace (most recent call first):\n    [0] _sink (res://harbour.gd:52)\n"
									"-- END OF GDSCRIPT BACKTRACE --\n================\nafter\n",
			LogFilter());
	REQUIRE(scripts.size() == 1);
	CHECK(scripts[0].stack.find("[0] _sink (res://harbour.gd:52)") != std::string::npos);
	CHECK(scripts[0].stack.find("after") == std::string::npos);
	CHECK(entries_of("CrashHandlerException: Program crashed", LogFilter()).size() == 1);
}

TEST_CASE("the log of a game is found after a later game took its file") {
	const TestFolder folder;
	const auto log_of = [](const std::string &id) { return "Godot\nThe name of this game is " + id + ".\nI am " + id + "\n"; };
	Session session;
	session.id = "game-0001";
	session.log_file = folder.file("godot.log", log_of("game-0001"));
	CHECK(ended_log(session, "").value_or(FileEnd()).text.ends_with("I am game-0001\n"));
	folder.file("godot2026-12-28T10.00.00.log", log_of("game-0001"));
	folder.file("godot2026-12-28T09.00.00.log", log_of("game-0003"));
	folder.file("other.log", log_of("game-0004"));
	folder.file("godot.log", log_of("game-0002"));
	CHECK(ended_log(session, "").value_or(FileEnd()).text.ends_with("I am game-0001\n"));
	session.id = "game-0004";
	CHECK_FALSE(ended_log(session, "").has_value());
	// The output has more than the log: also what a crash wrote.
	CHECK(ended_log(session, folder.file("output", "out")).value_or(FileEnd()).text == "out");
	CHECK_FALSE(ended_log(Session(), folder.path + "/none").has_value());
}

TEST_CASE("the end of a file starts with a whole line") {
	const TestFolder folder;
	const std::string file = folder.file("a.log", "first line\nsecond\nthird\n");
	CHECK(read_file_end(file, 1'000).value_or(FileEnd()).text == "first line\nsecond\nthird\n");
	CHECK_FALSE(read_file_end(file, 1'000).value_or(FileEnd()).is_cut);
	const FileEnd end = read_file_end(file, 15).value_or(FileEnd());
	CHECK(end.text == "second\nthird\n");
	CHECK(end.is_cut);
	// A launcher may write in an old code page.
	CHECK(read_file_end(folder.file("b.log", "caf\x82\n"), 10).value_or(FileEnd()).text == "caf\ufffd\n");
	CHECK_FALSE(read_file_end(folder.path + "/none", 10).has_value());
}

TEST_CASE("an output file is cut while its writer goes on, and keeps its last lines") {
	const TestFolder folder;
	const std::string file = folder.path + "/out.log";
	std::ofstream writer(std::filesystem::path(file), std::ios::binary | std::ios::app);
	for (int line = 0; line < 1'000; ++line) {
		writer << "line " << line << "\n";
	}
	writer.flush();
	std::uint64_t cut = 0;
	cut_output(file, 1 << 20, 100, cut);
	CHECK(cut == 0);
	const std::uint64_t size = std::filesystem::file_size(file);
	cut_output(file, 1'000, 100, cut);
	CHECK(cut == size - 100);
	const FileEnd end = read_file_end(file, 1 << 20).value_or(FileEnd());
	CHECK(end.is_cut);
	CHECK(end.text.starts_with("line 9"));
	CHECK(end.text.ends_with("line 999\n"));
	CHECK(end.text.size() <= 100);
	// The writer goes on where it was, and only what came since counts for the next cut.
	writer << "goes on\n"
		   << std::flush;
	cut_output(file, 1'000, 10, cut);
	CHECK(cut == size - 100);
	CHECK(ended_log(Session(), file).value_or(FileEnd()).text == end.text + "goes on\n");
	cut_output(file, 100, 10, cut);
	CHECK(ended_log(Session(), file).value_or(FileEnd()).text == "goes on\n");
}

TEST_CASE("an output file has its limit also on a drive that cannot free a part of a file") {
	const TestFolder folder;
	const std::string file = folder.path + "/out.log";
	std::ofstream writer(std::filesystem::path(file), std::ios::binary | std::ios::app);
	const auto cannot = [](const std::string &, std::uint64_t) { return false; };
	std::uint64_t cut = 0;
	for (int line = 0; line < 300; ++line) {
		writer << "line " << line << "\n"
			   << std::flush;
		cut_output(file, 1'000, 100, cut, cannot);
		REQUIRE(std::filesystem::file_size(file) <= 1'000);
		const FileEnd end = read_file_end(file, 1 << 20).value_or(FileEnd());
		REQUIRE(end.text.starts_with("line "));
		REQUIRE(end.text.ends_with("line " + std::to_string(line) + "\n"));
	}
	CHECK(read_file_end(file, 1 << 20).value_or(FileEnd()).is_cut);
}

TEST_CASE("no secret of a log file leaves, and an error after it is still there") {
	SecretTexts texts;
	const std::vector<std::string> before{ "", "ERROR: ", "WARNING: two\n", "ERROR: many\nlines " };
	for (int round = 0; round < SecretTexts::ROUNDS; ++round) {
		std::string printed = texts.next();
		// The limit that log_file_entries names: a value with a whole error of the engine in it.
		printed = before[static_cast<std::size_t>(round) % before.size()] + printed;
		if (log_file_entries(printed).ends.size() > 2) {
			continue;
		}
		LogRing ring;
		read_log("before\n" + printed + "\nERROR: bad\n   at: f (a.cpp:1)\nafter\n", EVERYTHING, ring, gubbins::logic::Redactor());
		const auto entries = ring.read(0, LogRing::MOST_BYTES, EVERYTHING).entries;
		for (const LogEntry &entry : entries) {
			REQUIRE_MESSAGE(!SecretTexts::shows(entry.text + entry.stack), printed);
		}
		REQUIRE(entries.size() >= 4);
		REQUIRE(entries.front().text == "before");
		REQUIRE(entries.back().text == "after");
		REQUIRE(entries[entries.size() - 2].text.starts_with("bad\n"));
	}
}

TEST_CASE("only the engine's own form of an error or a crash ends what a secret hides") {
	const auto shown = [](const std::string &after) {
		return gubbins::logic::Redactor().redact_each(log_file_entries("token: a\n" + after)).text.find("wombat") != std::string::npos;
	};
	CHECK(shown("ERROR: wombat\n   at: f (a.cpp:1)\n"));
	CHECK(shown("SCRIPT ERROR: bad\n          at: _ready (res://token.gd:7)\n          GDScript backtrace (most recent call first):\n              [0] wombat (res://token.gd:7)\n"));
	CHECK(shown("ERROR: Unexpected token: [\r\n   at: wombat (res://a.gd:7)\r\n"));
	CHECK(shown("CrashHandlerException: Program crashed\nEngine version: Godot Engine v4.8\nwombat\n"));
	CHECK(shown("CrashHandlerException: Program crashed with signal 4\r\nEngine version: Godot Engine v4.8\r\nwombat\n"));
	CHECK(shown("handle_crash: Program crashed with signal 11\nEngine version: Godot Engine v4.8\nwombat\n"));
	CHECK_FALSE(shown("wombat\n"));
	CHECK_FALSE(shown("ERROR: wombat\n"));
	CHECK_FALSE(shown(" ERROR: wombat\n   at: f (a.cpp:1)\n"));
	CHECK_FALSE(shown("ERROR: wombat\n at: f (a.cpp:1)\n"));
	CHECK_FALSE(shown("ERROR: wombat\n   at: f (a.cpp)\n"));
	CHECK_FALSE(shown("ERROR: wombat\n   at: f\n"));
	CHECK_FALSE(shown("CrashHandlerException: Program crashed\nwombat\n"));
}

TEST_CASE("a file that lost its start loses the rest of a value with it") {
	const TestFolder folder;
	const auto kept = [&folder](const std::string &tail) {
		const std::string file = folder.file("cut", std::string(100, '.') + "\n" + tail);
		return read_file_end(file, tail.size() + 10).value_or(FileEnd()).text;
	};
	CHECK(kept("\t\"wombat\"\n\t]\n}\nnext\n") == "next\n");
	CHECK(kept("MIIE\nwombat\n-----END PRIVATE KEY-----\nnext\n") == "next\n");
	CHECK(kept("next\n-----BEGIN X-----\n-----END X-----\n").starts_with("next\n"));
	CHECK(kept("wombat\n-----END PRIVATE KEY-----").empty());
}
