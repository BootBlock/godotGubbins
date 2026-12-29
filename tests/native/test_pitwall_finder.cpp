// Pins how the program finds a game. The regressions each catches: a game of another project, a process that is gone or
// another one with its number taken for a game, a guess between two games, and a project that is not found from inside.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/game_finder.h"
#include "remote_support.h"

using namespace gubbins::pitwall;
using namespace gubbins::remote;

namespace {

/// Two projects, and the link's folder, which has no session yet.
struct World {
	World() {
		for (const char *name : { "/game/levels", "/other" }) {
			std::filesystem::create_directories(path_of(path + name));
		}
		REQUIRE(write_private_file(path + "/game/project.godot", "config_version=5\n\n[application]\n\nconfig/name=\"The \\\"Harbour\\\"\"\n"));
		REQUIRE(write_private_file(path + "/other/project.godot", "[other]\nconfig/name=\"no\"\n[application]\nrun/x=1\n"));
	}
	~World() {
		std::error_code ignored;
		std::filesystem::remove_all(path_of(path), ignored);
	}
	Session add(const std::string &id, const std::string &project, bool runs = true) const {
		Session session;
		session.id = id;
		session.process_id = own_process_id();
		// The same number, but of another process.
		session.process_start = process_start(session.process_id).value_or(0) + (runs ? 0 : 1);
		session.token = "secret";
		session.project = project;
		session.name = "The \"Harbour\"";
		session.scene = "res://" + id + ".tscn";
		session.opened = now_s() - 40;
		REQUIRE(write_session(private_subfolder(path, "sessions"), session));
		return session;
	}
	GameFinder finder() const { return GameFinder(find_project(path + "/game").value(), path); }

	const std::string path = private_subfolder(test_folder(), test_name());
};

std::string refused(const GameFinder &finder, std::string_view id, bool ended_too) {
	ToolAnswer problem;
	CHECK_FALSE(finder.pick(id, ended_too, problem).has_value());
	CHECK(problem.is_error);
	return problem.text;
}

} // namespace

TEST_CASE("the project is the nearest folder upwards that has one") {
	const World world;
	const auto project = find_project(world.path + "/game/levels");
	REQUIRE(project.has_value());
	CHECK(std::filesystem::equivalent(path_of(project->folder), path_of(world.path + "/game")));
	CHECK(project->name == "The \"Harbour\"");
	CHECK_FALSE(project->folder.ends_with('/'));
	CHECK(find_project(world.path + "/game/")->folder == project->folder);
	CHECK(find_project(world.path + "/other")->name.empty());
	CHECK_FALSE(find_project(world.path).has_value());
}

TEST_CASE("only the games of the project are listed, and one whose process is gone has ended") {
	const World world;
	world.add("mine-0001", world.path + "/game/");
	world.add("other-0002", world.path + "/other");
	world.add("gone-0003", world.path + "/game", false);
	world.add("exported-0004", "");
	const auto sessions = world.finder().list();
	REQUIRE(sessions.size() == 3);
	for (const Session &session : sessions) {
		CHECK(session.id != "other-0002");
		CHECK((session.ended != 0) == (session.id == "gone-0003"));
	}
	// A project without a name has no exported games.
	const GameFinder other(find_project(world.path + "/other").value(), world.path);
	CHECK(other.list().size() == 1);
}

TEST_CASE("the only game that runs needs no name, and nothing is guessed between two") {
	const World world;
	const GameFinder finder = world.finder();
	CHECK(refused(finder, "", true).starts_with("no_game: "));
	world.add("gone-0001", world.path + "/game", false);
	const std::string none = refused(finder, "", true);
	CHECK(none.starts_with("no_game: "));
	CHECK(none.find("gone-0001") != std::string::npos);
	CHECK(refused(finder, "", false).find("gone-0001") == std::string::npos);

	world.add("one-0002", world.path + "/game");
	ToolAnswer problem;
	REQUIRE(finder.pick("", false, problem).has_value());
	CHECK(finder.pick("", false, problem)->id == "one-0002");
	CHECK(finder.pick("gone-0001", true, problem)->id == "gone-0001");
	CHECK(refused(finder, "gone-0001", false).starts_with("game_ended: "));
	CHECK(refused(finder, "none-0009", true).find("Running: one-0002 (res://one-0002.tscn, started 4") != std::string::npos);

	world.add("two-0003", world.path + "/game");
	const std::string several = refused(finder, "", true);
	CHECK(several.starts_with("several_games: "));
	CHECK(several.find("one-0002") != std::string::npos);
	CHECK(several.find("two-0003") != std::string::npos);
	CHECK(several.find("gone-0001") == std::string::npos);
	CHECK(finder.pick("two-0003", false, problem)->id == "two-0003");
}

TEST_CASE("a time is short to read") {
	CHECK(duration_text(-3) == "0 s");
	CHECK(duration_text(119) == "119 s");
	CHECK(duration_text(120) == "2 min");
	CHECK(duration_text(7'200) == "2 h");
}

TEST_CASE("the physics steps of a project are those that it sets, or the engine's default") {
	const World world;
	CHECK(physics_steps_a_second(world.path + "/other") == 60);
	const std::string file = world.path + "/other/project.godot";
	std::ofstream(file) << "[display]\ncommon/physics_ticks_per_second=30\n\n[physics]\n\ncommon/physics_ticks_per_second=120\ncommon/max_physics_steps_per_frame=8\n";
	CHECK(physics_steps_a_second(world.path + "/other") == 120);
	std::ofstream(file) << "[physics]\ncommon/physics_ticks_per_second=0\n";
	CHECK(physics_steps_a_second(world.path + "/other") == 60);
	CHECK(physics_steps_a_second(world.path + "/nothing") == 60);
}
