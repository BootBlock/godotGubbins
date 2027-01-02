// Pins the session file, by which the pitwall program finds a game. The regressions each catches: a value lost between
// the two ends; a file of another kind taken for a game; an id that is no safe file name; a later process taken for the
// game; a token that stays after its game ended; the file of a game that runs removed, or an old one kept for ever; a
// file that names another file; a log file that the engine does not write.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>

#include "modules/remote/logic/session_file.h"
#include "modules/remote/platform/system.h"
#include "remote_support.h"

using namespace gubbins::remote;

namespace {

constexpr std::int64_t NOW = 1'800'000'000;

/// A session of this process, which runs.
Session own_session(const std::string &id) {
	Session session;
	session.id = id;
	session.process_id = own_process_id();
	session.process_start = process_start(session.process_id).value_or(0);
	session.address = "address";
	session.token = "secret";
	session.project = "/Games\\\xC3\x89t\xC3\xA9 \"one\"";
	session.name = "\xC3\x89t\xC3\xA9";
	session.scene = "res://harbour.tscn";
	session.version = "1.2.3";
	session.log_file = "/logs/godot.log";
	session.user_folder = "/users/data";
	session.starter = "value";
	session.opened = NOW - 100;
	return session;
}

/// A folder of its own for each test.
struct Folder {
	const std::string path = private_subfolder(test_folder(), test_name());
	~Folder() {
		std::error_code ignored;
		std::filesystem::remove_all(std::filesystem::path(path), ignored);
	}
};

} // namespace

TEST_CASE("a session file gives back each value that was written") {
	const Session session = own_session("harbour-4f2a");
	const auto read = read_session(session_text(session));
	REQUIRE(read.has_value());
	CHECK(read->id == session.id);
	CHECK(read->process_id == session.process_id);
	CHECK(read->process_start == session.process_start);
	CHECK(read->address == session.address);
	CHECK(read->token == session.token);
	CHECK(read->project == session.project);
	CHECK(read->name == session.name);
	CHECK(read->scene == session.scene);
	CHECK(read->version == session.version);
	CHECK(read->log_file == session.log_file);
	CHECK(read->user_folder == session.user_folder);
	CHECK(read->starter == session.starter);
	CHECK(read->opened == session.opened);
	CHECK(read->ended == 0);
	for (const char *text : { "", "[]", "7", "{}", R"({"id":"a"})", R"({"id":"","process_id":1,"process_start":1})",
				 R"({"id":"a","process_id":1.5,"process_start":1})", R"({"id":"a","process_id":1,"process_start":-1})" }) {
		CAPTURE(text);
		CHECK_FALSE(read_session(text).has_value());
	}
}

TEST_CASE("a game leaves what its watches said, and a long verdict never makes its file unreadable") {
	Session session = own_session("harbour-4f2a");
	session.verdicts = { { "agent", "budget", "1 broken: ai/\"think\"" }, { "other", "low", "" } };
	auto read = read_session(session_text(session));
	REQUIRE(read.has_value());
	REQUIRE(read->verdicts.size() == 2);
	CHECK(read->verdicts[0].client == "agent");
	CHECK(read->verdicts[0].watch == "budget");
	CHECK(read->verdicts[0].text == session.verdicts[0].text);
	CHECK(read->verdicts[1].client == "other");
	// Two bytes a letter, so that the limit falls inside one.
	std::string letters = "a";
	while (letters.size() <= 2 * MOST_VERDICT_BYTES) {
		letters += "\xC3\xA9";
	}
	session.verdicts.assign(64, { "agent", "budget", letters });
	const Folder folder;
	REQUIRE(write_session(folder.path, session));
	const std::vector<Session> listed = list_sessions(folder.path);
	REQUIRE(listed.size() == 1);
	REQUIRE(listed[0].verdicts.size() == 64);
	CHECK(listed[0].verdicts[0].text.size() > MOST_VERDICT_BYTES - 2);
	CHECK(listed[0].verdicts[0].text.ends_with("\xC3\xA9 [the rest is cut]"));
	CHECK(listed[0].verdicts[63].text == " [the rest is cut]");
}

TEST_CASE("an id has only letters, digits and dashes, and is never without a name") {
	CHECK(session_id("harbour", "4f2a99") == "harbour-4f2a");
	CHECK(session_id("Main Menu (old)", "4f2a99") == "main-menu-old-4f2a");
	CHECK(session_id("../..\\C:", "4f2a99") == "c-4f2a");
	CHECK(session_id("\xC3\x89", "4f2a99") == "game-4f2a");
	CHECK(session_id("", "4f2a99") == "game-4f2a");
	CHECK(session_id(std::string(100, 'a'), "4f2a99") == std::string(24, 'a') + "-4f2a");
}

TEST_CASE("the sessions of a folder are listed, the newest first, and no other file is one") {
	const Folder folder;
	Session old_one = own_session("old-0001");
	old_one.opened = NOW - 500;
	REQUIRE(write_session(folder.path, old_one));
	REQUIRE(write_session(folder.path, own_session("new-0002")));
	// A copy under another name, so its id names the other file.
	REQUIRE(write_private_file(folder.path + "/copy.json", session_text(old_one)));
	REQUIRE(write_private_file(folder.path + "/old-0001.txt", session_text(old_one)));
	REQUIRE(write_private_file(folder.path + "/broken.json", "{"));
	const auto sessions = list_sessions(folder.path);
	REQUIRE(sessions.size() == 2);
	CHECK(sessions[0].id == "new-0002");
	CHECK(sessions[1].id == "old-0001");
	CHECK(has_session(folder.path, "old-0001"));
	CHECK_FALSE(has_session(folder.path, "old-0002"));
	CHECK(list_sessions(folder.path + "/none").empty());
}

TEST_CASE("only the process that wrote the file is taken for the game") {
	Session session = own_session("harbour-4f2a");
	CHECK(still_runs(session));
	++session.process_start;
	CHECK_FALSE(still_runs(session));
	--session.process_start;
	session.ended = NOW;
	CHECK_FALSE(still_runs(session));
}

TEST_CASE("a tidy ends what is gone, keeps what runs, and removes what is old") {
	const Folder folder;
	const Session running = own_session("runs-0001");
	Session gone = own_session("gone-0002");
	++gone.process_start;
	Session kept = own_session("kept-0003");
	kept.ended = NOW - KEEP_ENDED_S;
	Session old_one = own_session("old-0004");
	old_one.ended = NOW - KEEP_ENDED_S - 1;
	for (const Session &session : { running, gone, kept, old_one }) {
		REQUIRE(write_session(folder.path, session));
	}
	const std::string draft = folder.path + "/draft.tmp";
	const std::string old_draft = folder.path + "/old.tmp";
	REQUIRE(write_private_file(draft, "{"));
	REQUIRE(write_private_file(old_draft, "{"));
	std::filesystem::last_write_time(old_draft,
			std::filesystem::file_time_type::clock::now() - std::chrono::seconds(KEEP_ENDED_S + 60));

	const auto left = tidy_sessions(folder.path, folder.path, NOW);
	REQUIRE(left.size() == 3);
	for (const Session &session : left) {
		CHECK((session.ended == 0) == (session.id == "runs-0001"));
		CHECK(session.token.empty() == (session.id == "gone-0002"));
	}

	const auto read = [&](const char *id) { return read_session(read_file(folder.path + "/" + id + ".json", 4096).value_or("")); };
	REQUIRE(read("runs-0001").has_value());
	CHECK(read("runs-0001")->token == "secret");
	CHECK(read("runs-0001")->ended == 0);
	REQUIRE(read("gone-0002").has_value());
	CHECK(read("gone-0002")->token.empty());
	CHECK(read("gone-0002")->ended == NOW);
	CHECK(read("gone-0002")->log_file == gone.log_file);
	CHECK(read("kept-0003").has_value());
	CHECK_FALSE(has_session(folder.path, "old-0004"));
	CHECK(std::filesystem::exists(draft));
	CHECK_FALSE(std::filesystem::exists(old_draft));
}

TEST_CASE("the log file is the one that the engine takes from the command line") {
	CHECK(log_file_argument({ "game", "--log-file", "a.log", "--path", "." }) == "a.log");
	CHECK(log_file_argument({ "game", "--log-file", "a.log", "--log-file", "b.log" }) == "b.log");
	CHECK(log_file_argument({ "game", "--log-file" }).empty());
	for (const std::string own : { "--", "++" }) {
		CHECK(log_file_argument({ "game", own, "--log-file", "own.log" }).empty());
		CHECK(log_file_argument({ "game", "--log-file", "a.log", own, "--log-file", "own.log" }) == "a.log");
	}
}
