// Pins what the agent reads and what its calls do, against a desk of the link without an engine. The regressions each
// catches: a call that reaches another game or waits for one that hangs, a log entry lost or given twice, a wait that ends
// late or never, a private value that this program lets through, and a game that is ended although this program did not start
// it. tools/pitwall_check.py does the same with the real engine.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "child_program.h"
#include "core/machine_names.h"
#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/kept_runs.h"
#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/node_text.h"
#include "modules/remote/logic/folder_files.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/script_hash.h"
#include "modules/remote/platform/system.h"
#include "pitwall/log_file.h"
#include "pitwall/platform/child_process.h"
#include "pitwall/lifeline.h"
#include "pitwall/started_games.h"
#include "pitwall/tools.h"
#include "remote_support.h"

using namespace gubbins::pitwall;
using namespace gubbins::remote;

namespace {

bool has(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

struct World {
	World() {
		std::filesystem::create_directories(path_of(path + "/game"));
		REQUIRE(write_private_file(path + "/game/project.godot", "[application]\nconfig/name=\"Harbour\"\n"));
	}
	~World() {
		std::error_code ignored;
		std::filesystem::remove_all(path_of(path), ignored);
	}
	Tools::Options options(std::vector<std::string> engine = {}) const {
		return { find_project(path + "/game").value(), path, std::move(engine), 5'000 };
	}
	const std::string path = private_subfolder(test_folder(), test_name());
};

struct Endless : Work {
	Progress step() override { return Progress::NEXT_FRAME; }
	Answer answer() override { return {}; }
};

/// Gives this computer a user whose name is private. The own name of a build machine can be a common word, such as
/// "runner", which stays readable.
struct PrivateName {
	static constexpr const char *NAME = "quillonbray";

	PrivateName() { set(NAME); }
	~PrivateName() { set(before.c_str()); }
	PrivateName(const PrivateName &) = delete;
	PrivateName &operator=(const PrivateName &) = delete;

	static void set(const char *value) {
#if defined(_WIN32)
		_putenv_s("LOGNAME", value);
#else
		setenv("LOGNAME", value, 1);
#endif
	}
	const std::string before = gubbins::environment_value("LOGNAME");
};

/// A desk whose main thread is asked by nobody: `work` answers as if it had begun, or not at all.
struct FakeGame {
	FakeGame(const World &world, const std::string &id) : folder(private_subfolder(world.path, "sessions")) {
		session.id = id;
		session.process_id = own_process_id();
		session.process_start = process_start(session.process_id).value_or(0);
		session.address = socket_address(test_folder(), "test", test_name());
		session.token = std::string(64, 'a');
		session.project = world.path + "/game";
		session.scene = "res://main.tscn";
		session.opened = now_s();
		Desk::Options options;
		std::string problem;
		options.socket = LocalSocket::listen(session.address, problem);
		REQUIRE_MESSAGE(options.socket != nullptr, problem);
		options.token = session.token;
		options.calls.push_back({ "status", [this](const JsonObject &arguments) {
									 ++status_calls;
									 std::this_thread::sleep_for(std::chrono::milliseconds(state_ms.exchange(0)));
									 Answer answer{ {}, {}, { { "state", std::string(state.load()) }, { "scene", std::string("Main") }, { "scene_file", std::string("res://main.tscn") }, { "errors", std::int64_t{ 1 } }, { "warnings", std::int64_t{ 0 } }, { "frame", std::int64_t{ 812 } } }, {} };
									 if (arguments.has("runs") && knows_runs) {
										 answer.fields.emplace_back("runs", run_lines(arguments));
									 }
									 if (is_silent) {
										 answer.fields.emplace_back("silent_ms", std::int64_t{ 2'000 });
									 }
									 if (const std::int64_t quiet = log_ms; quiet >= 0) {
										 answer.fields.emplace_back("log_ms", quiet);
									 }
									 return answer;
								 },
				nullptr });
		options.calls.push_back({ "watch_on", [this](const JsonObject &arguments) {
									 ++begins;
									 const std::lock_guard lock(watches_mutex);
									 if (!refuses.empty()) {
										 return Answer::refusal(gubbins::remote::code::BAD_VALUE, refuses);
									 }
									 watches[std::string(arguments.text("name").value_or(""))] = std::string(arguments.text("client").value_or(""));
									 return Answer{ {}, {}, { { "run_s", std::int64_t{ 120 } }, { "whole_run", arguments.flag("whole_run").value_or(false) } }, {} };
								 },
				nullptr });
		options.calls.push_back({ "watch_off", [this](const JsonObject &arguments) {
									 const std::string name(arguments.text("name").value_or(""));
									 const std::lock_guard lock(watches_mutex);
									 return Answer{ {}, {}, { { "ended", static_cast<std::int64_t>(std::erase_if(watches, [&name](const auto &one) { return name.empty() || one.first == name; })) } }, {} };
								 },
				nullptr });
		options.calls.push_back({ "waits", [this](const JsonObject &) {
									 ++wait_calls;
									 Answer answer;
									 answer.fields = { { "is_known", shows_waits.load() }, { "waits", std::int64_t{ 0 } }, { "signals", std::int64_t{ waiting == nullptr ? 0 : 1 } }, { "frames", std::int64_t{ 1 } }, { "process_frame", waiting != nullptr && std::string_view(waiting).starts_with("SceneTree: process") } };
									 if (waiting != nullptr) {
										 answer.long_text.add("\n    " + std::string(waiting));
									 }
									 return answer;
								 },
				nullptr });
		options.calls.push_back({ "scripts", [this](const JsonObject &arguments) {
									 ++script_calls;
									 std::string states;
									 const std::vector<std::string_view> hashes = arguments.texts("hashes");
									 for (const std::string_view path : arguments.texts("paths")) {
										 const auto loaded = loaded_scripts.find(std::string(path));
										 states += loaded == loaded_scripts.end() ? 'n' : script_hash(loaded->second) == hashes[states.size()] ? 's' : 'd';
									 }
									 return Answer{ {}, {}, { { "states", states } }, {} };
								 },
				nullptr });
		options.calls.push_back({ "logs", [this](const JsonObject &arguments) {
									 ++log_calls;
									 std::this_thread::sleep_for(std::chrono::milliseconds(first_log_ms.exchange(0)));
									 const LogPage page = ring.read(arguments.number("after").value_or(0), most_bytes, log_filter(arguments.texts("kinds")).value());
									 Answer answer{ {}, {}, { { "next", page.next }, { "has_more", page.has_more }, { "lost", page.lost } }, {} };
									 answer.messages = log_entries(page);
									 return answer;
								 },
				nullptr });
		options.calls.push_back({ "stop", [this](const JsonObject &) {
									 ++stops;
									 return Answer();
								 },
				nullptr });
		// Nobody serves the main thread's work, and it is not taken back while a test runs.
		options.calls.push_back({ "step", nullptr, [this](const JsonObject &, Answer &) {
									 ++steps;
									 return std::make_unique<Endless>();
								 } });
		// Its text is too long for the JSON of a message.
		options.calls.push_back({ "tree", [this](const JsonObject &arguments) {
									 asked_depth = arguments.number("depth").value_or(-1);
									 Answer answer;
									 answer.fields = { { "nodes", std::int64_t{ 40'000 } }, { "looked_at", std::int64_t{ 50'000 } }, { "frames", std::int64_t{ 3 } }, { "is_cut", !arguments.text("find").has_value() } };
									 for (int node = 0; node < 40'000; ++node) {
										 answer.long_text.add((node == 0 ? "" : "\n") + ("Node" + std::to_string(node)) + " (Node3D) of marigold");
									 }
									 return answer;
								 },
				nullptr });
		options.calls.push_back({ "node", [](const JsonObject &arguments) {
									 Answer answer;
									 answer.long_text.add(arguments.text("path").value_or("none"));
									 for (const std::string_view name : arguments.texts("properties")) {
										 answer.long_text.add("|" + std::string(name));
									 }
									 answer.long_text.add("|" + marked_string("Hello\nmarigold"));
									 return answer;
								 },
				nullptr });
		options.calls.push_back({ "picture", [](const JsonObject &arguments) {
									 Answer answer;
									 answer.fields = { { "type", std::string("image/png") }, { "width", arguments.number("max_side").value_or(0) }, { "height", std::int64_t{ 9 } }, { "view_width", std::int64_t{ 2560 } }, { "view_height", std::int64_t{ 1440 } }, { "stopped_us", std::int64_t{ 1'200 } }, { "frame", std::int64_t{ 809 } } };
									 answer.block = std::string("\x89PNG\0marigold", 13);
									 return answer;
								 },
				nullptr, false, &Rights::picture });
		options.redactor = gubbins::logic::Redactor({ {}, {}, { "marigold" }, {} });
		options.ask_main = [] {};
		options.begin_ms = 10 * HUNG_MS;
		desk = std::make_unique<Desk>(std::move(options));
		REQUIRE(write_session(folder, session));
	}
	void add(const std::string &text, LogKind kind = LogKind::ENGINE_ERROR) {
		LogEntry entry;
		entry.kind = kind;
		entry.text = text;
		ring.add(std::move(entry));
	}

	/// What the game says of each watch of the call that it has.
	std::string run_lines(const JsonObject &arguments) {
		const std::lock_guard lock(watches_mutex);
		std::string lines;
		for (const std::string_view name : arguments.texts("runs")) {
			if (watches.contains(std::string(name))) {
				lines += (lines.empty() ? "" : "\n") + std::string(name) + " 1 broken of " + std::string(name) + ".";
			}
		}
		return lines;
	}
	/// The name of the agent's program for the watch `name`, or empty where the game has no such watch.
	std::string client_of(const std::string &name) {
		const std::lock_guard lock(watches_mutex);
		return watches.contains(name) ? watches.at(name) : std::string();
	}
	void refuse(const std::string &reason) {
		const std::lock_guard lock(watches_mutex);
		refuses = reason;
	}

	const std::string folder;
	Session session;
	std::mutex watches_mutex;
	/// The watches of agents, each with the name of the agent's program, and why the game refuses another one.
	std::map<std::string, std::string> watches;
	std::string refuses;
	std::atomic<int> begins{ 0 };
	/// Whether its library knows of watches for a whole run.
	std::atomic<bool> knows_runs{ true };
	LogRing ring;
	std::size_t most_bytes = 60;
	std::atomic<const char *> state{ "running" };
	/// Whether the main thread does not answer.
	std::atomic<bool> is_silent{ false };
	std::atomic<int> status_calls{ 0 };
	/// How long the next answer to `status` takes.
	std::atomic<std::int64_t> state_ms{ 0 };
	std::atomic<int> wait_calls{ 0 };
	std::atomic<int> script_calls{ 0 };
	/// The text of each script that the game has loaded, by its path.
	std::map<std::string, std::string> loaded_scripts;
	/// Whether the engine shows an `await` in the way that the game's end knows.
	std::atomic<bool> shows_waits{ true };
	/// The line of the one signal that something waits for, or null.
	const char *waiting = nullptr;
	std::atomic<int> log_calls{ 0 };
	/// How long the next answer to `logs` takes.
	std::atomic<std::int64_t> first_log_ms{ 0 };
	/// How long ago the last line of the log came, or below 0 before the first.
	std::atomic<std::int64_t> log_ms{ -1 };
	std::atomic<int> stops{ 0 };
	std::atomic<int> steps{ 0 };
	std::atomic<std::int64_t> asked_depth{ 0 };
	std::unique_ptr<Desk> desk;
};

ToolAnswer run(Tools &tools, const std::string &name, const std::string &arguments, const Interest &interest = Interest()) {
	const JsonDocument document = read_json(arguments);
	REQUIRE(document != nullptr);
	return tools.run(name, JsonObject(yyjson_doc_get_root(document.get())), interest);
}

} // namespace

TEST_CASE("status describes each game of the project on a line") {
	const World world;
	Tools tools(world.options());
	CHECK(run(tools, "session", R"({"action":"status"})").text == "No running game with a Pitwall link in Harbour.");
	const FakeGame one(world, "main-0001");
	const FakeGame two(world, "main-0002");
	Session ended = one.session;
	ended.id = "main-0003";
	REQUIRE(end_session(one.folder, ended, now_s() - 5));
	const std::string text = run(tools, "session", R"({"action":"status"})").text;
	CHECK(text.starts_with("2 running games with a Pitwall link in Harbour.\n"));
	CHECK(has(text, "main-0001: running, process frame 812. Scene res://main.tscn (Main). 1 error, 0 warnings. Started "));
	CHECK(has(text, "\nmain-0002: running"));
	CHECK(has(text, "their logs can be read:\nmain-0003: ended "));
	const std::string only = run(tools, "session", R"({"action":"status","game":"main-0002"})").text;
	CHECK(has(only, "main-0002"));
	CHECK_FALSE(has(only, "main-0001"));
	CHECK(run(tools, "session", R"({"action":"status","game":"none-1"})").text.starts_with("no_game: "));
}

TEST_CASE("status tells the age of the last log line only for a long silence, or for a game that gives no frame") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	const auto status = [&tools] { return run(tools, "session", R"({"action":"status"})").text; };
	game.log_ms = 4'999;
	CHECK_FALSE(has(status(), "last log line"));
	game.log_ms = 5'000;
	CHECK(has(status(), "0 warnings. The last log line came 5 s ago. Started "));
	game.log_ms = 0;
	game.state = "not_answering";
	game.is_silent = true;
	CHECK(has(status(), " The last log line came 0 s ago."));
}

TEST_CASE("status tells of open waits only where it was asked, and never calls a list empty that it cannot know") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	CHECK_FALSE(has(run(tools, "session", R"({"action":"status"})").text, "Open waits"));
	CHECK(game.wait_calls == 0);
	CHECK(has(run(tools, "session", R"({"action":"status","waits":true})").text, "\n  Open waits: 0 `await`"));
	CHECK(game.wait_calls == 1);
	game.shows_waits = false;
	const std::string text = run(tools, "session", R"({"action":"status","waits":true})").text;
	CHECK(has(text, "\n  Open waits: not known, because this engine"));
	CHECK_FALSE(has(text, "0 `await`"));
}

TEST_CASE("status says that nobody knows which function waits, and how to find it") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	const std::string call = R"({"action":"status","waits":true})";
	CHECK_FALSE(has(run(tools, "session", call).text, "Which function waits"));
	game.waiting = "/root/Main: door_opened";
	const std::string text = run(tools, "session", call).text;
	CHECK(has(text, "\n    /root/Main: door_opened\n  Which function waits: not known, "));
	CHECK_FALSE(has(text, "Loops that can wait"));
	game.waiting = "SceneTree: process_frame";
	CHECK(has(run(tools, "session", call).text, "\n  Loops that can wait for the next frame: none found in the loaded scripts."));
	CHECK(game.script_calls == 0);
}

TEST_CASE("status lists the loops of the loaded scripts that can wait for the next frame") {
	const PrivateName user;
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	game.waiting = "SceneTree: process_frame";
	const std::string call = R"({"action":"status","waits":true})";
	const std::string folder = world.path + "/game/";
	const auto write = [&](const std::string &name, const std::string &text) { REQUIRE(write_private_file(folder + name, text)); };
	const std::string helper = "class_name Frames\nstatic func next(tree):\n\tfor turn in 2:\n\t\tawait tree.process_frame\n";
	const std::string loader = "func run():\n\twhile true:\n\t\tawait Frames.next(get_tree())\n";
	write("helper.gd", helper);
	write("loader.gd", loader);
	write("unused.gd", loader);
	game.loaded_scripts = { { "res://helper.gd", helper }, { "res://loader.gd", "\xEF\xBB\xBF" + loader } };
	const std::string text = run(tools, "session", call).text;
	CHECK_MESSAGE(has(text, "frame: 2 places in 2 loaded scripts. Scripts with a `while` loop first. Nothing here shows that one of them waits now:"
							"\n    res://loader.gd: line 3 while (next)\n    res://helper.gd: line 4 for\n  A name in brackets"), text);
	CHECK_FALSE(has(text, "?)"));

	// The text of these paths does not come from the game, and is made private here.
	const std::string own = PrivateName::NAME;
	write(own + ".gd", loader);
	game.loaded_scripts.emplace("res://" + own + ".gd", loader);
	const std::string hidden = run(tools, "session", call).text;
	CHECK(has(hidden, ".gd: line 3 while (next)\n"));
	CHECK_FALSE(has(hidden, own));
	game.loaded_scripts.erase("res://" + own + ".gd");

	// The game has the old text, and the program reads the new one.
	write("loader.gd", "# A new line.\n" + loader);
	const std::string changed = run(tools, "session", call).text;
	CHECK_MESSAGE(has(changed, "res://loader.gd: line 4 while (next). The file changed after the game loaded it, so the lines may differ\n"), changed);

	std::string many;
	for (int place = 0; place < 10; ++place) {
		many += "func run" + std::to_string(place) + "():\n\twhile true:\n\t\tawait process_frame\n";
	}
	for (int script = 0; script < 25; ++script) {
		const std::string name = "many" + std::to_string(script) + ".gd";
		write(name, many);
		game.loaded_scripts.emplace("res://" + name, many);
	}
	const std::string cut = run(tools, "session", call).text;
	CHECK_MESSAGE(has(cut, "frame: 252 places in 27 loaded scripts, the first 20 scripts."), cut);
	CHECK(has(cut, " and 2 more\n"));
	std::size_t lines = 0;
	for (std::size_t at = cut.find("\n    res://"); at != std::string::npos; at = cut.find("\n    res://", at + 1)) {
		++lines;
	}
	CHECK(lines == 20);
}

TEST_CASE("status waits as long as it may while the games run, and then says how they are") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	const auto began = std::chrono::steady_clock::now();
	const std::string text = run(tools, "session", R"({"action":"status","wait_s":2})").text;
	CHECK(std::chrono::steady_clock::now() - began >= std::chrono::seconds(2));
	CHECK_MESSAGE(has(text, "in Harbour. Waited 2 of 2 s.\nmain-0001: running"), text);
	// Without a game there is nothing to wait for, and a client that no longer waits ends the call.
	const auto left = std::chrono::steady_clock::now();
	CHECK(run(tools, "session", R"({"action":"status","game":"none-1","wait_s":50})").text.starts_with("no_game: "));
	Interest gone;
	gone.end();
	run(tools, "session", R"({"action":"status","wait_s":50})", gone);
	CHECK(std::chrono::steady_clock::now() - left < std::chrono::milliseconds(HUNG_MS));
}

TEST_CASE("status stops to wait when one of the games hangs or ends") {
	const World world;
	FakeGame healthy(world, "main-0001");
	FakeGame game(world, "main-0002");
	Tools::Options options = world.options();
	options.quit_ms = 50;
	Tools tools(std::move(options));
	const std::string call = R"({"action":"status","wait_s":50})";
	const auto began = std::chrono::steady_clock::now();
	std::thread hanging([&game] {
		comes_true([&game] { return game.status_calls >= 1; });
		game.is_silent = true;
	});
	CHECK(has(run(tools, "session", call).text, "main-0002: running, process frame 812, no frame for at least 2 s"));
	hanging.join();
	game.is_silent = false;
	// Its link closes, as at the end of a process.
	std::thread ending([&game, seen = game.status_calls.load()] {
		comes_true([&game, seen] { return game.status_calls > seen; });
		game.desk.reset();
	});
	CHECK(has(run(tools, "session", call).text, "main-0001: running"));
	ending.join();
	CHECK(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(HUNG_MS));
}

TEST_CASE("a tree that is longer than a message comes in pages without a loss, and without what is private") {
	const World world;
	Tools tools(world.options());
	const FakeGame game(world, "main-0001");
	std::string page = run(tools, "inspect", R"({"view":"tree","max_chars":40000})").text;
	CHECK(game.asked_depth == 3);
	CHECK(page.starts_with("main-0001: running, process frame 812. 40000 nodes, to depth 3, read over 3 frames. The rest is left out. Give a `path` or `find`. 40000 paths or private values were rewritten. Lines 1-"));
	int next = 0;
	for (;;) {
		CHECK(page.size() <= 40'000);
		const std::size_t cursor = page.find("next=");
		for (std::size_t line = page.find('\n'); line != std::string::npos; line = page.find('\n', line + 1)) {
			REQUIRE(page.substr(line + 1).starts_with("Node" + std::to_string(next) + " (Node3D) of <user>"));
			++next;
		}
		if (cursor == std::string::npos) {
			break;
		}
		const std::string name = page.substr(cursor + 5, page.find('\n', cursor) - cursor - 5);
		page = run(tools, "inspect", R"({"view":"tree","max_chars":40000,"cursor":")" + name + "\"}").text;
	}
	CHECK(next == 40'000);
	// A long status names a next page too, so `session` takes its word.
	page = run(tools, "inspect", R"({"view":"tree","max_chars":40000})").text;
	const std::size_t word = page.find("next=") + 5;
	const std::string name = page.substr(word, page.find('\n', word) - word);
	CHECK(has(run(tools, "session", R"({"action":"status","cursor":")" + name + "\"}").text, " (Node3D) of <user>"));
	CHECK(has(run(tools, "inspect", R"({"view":"tree","find":"class:Node3D"})").text, " 40000 nodes of 50000 found, "));
	CHECK(game.asked_depth == -1);
}

TEST_CASE("a node is read by its path, with the properties that the call names") {
	const World world;
	Tools tools(world.options());
	const FakeGame game(world, "main-0001");
	CHECK(run(tools, "inspect", R"({"view":"node"})").text.starts_with("bad_value: "));
	CHECK(run(tools, "inspect", R"({"view":"node","path":"Main/\"A","properties":["position:x","speed"]})").text ==
			"main-0001: running, process frame 812. 1 path or private value was rewritten.\nMain/\"A|position:x|speed|\"Hello\\n<user>\"");
}

TEST_CASE("a picture comes only where the person allowed it, with its bytes as they are") {
	const World world;
	const FakeGame game(world, "main-0001");
	Tools careful(world.options());
	const ToolAnswer refused = run(careful, "inspect", R"({"view":"screenshot"})");
	CHECK(refused.is_error);
	CHECK(refused.text.starts_with("not_allowed: "));
	CHECK(refused.picture.empty());
	Tools::Options options = world.options();
	options.rights.picture = true;
	Tools tools(std::move(options));
	const ToolAnswer answer = run(tools, "inspect", R"({"view":"screenshot","max_side":64})");
	CHECK(answer.text == "main-0001: running, process frame 812. Picture of 64 x 9 pixels, from 2560 x 1440, as frame 809 was drawn. This renderer stopped the game for 2 ms to take the picture.");
	CHECK(answer.picture == std::string("\x89PNG\0marigold", 13));
	CHECK(answer.picture_type == "image/png");
	CHECK(has(run(tools, "inspect", R"({"view":"screenshot"})").text, "Picture of 1024 x 9 "));
}

TEST_CASE("logs gives every entry once, though the game sends them in parts") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	std::string expected;
	for (int count = 1; count <= 30; ++count) {
		game.add("problem " + std::to_string(count) + " of\nthe game");
		game.add("noise", LogKind::OUTPUT);
		expected += "\n#" + std::to_string(count * 2 - 1) + " error: problem " + std::to_string(count) + " of\nthe game";
	}
	const ToolAnswer all = run(tools, "logs", "{}");
	CHECK_FALSE(all.is_error);
	CHECK(all.text == "main-0001: running, process frame 812. 30 entries, the last number is #60." + expected);
	CHECK(game.log_calls > 5);
	const std::string later = run(tools, "logs", R"({"after":57,"kinds":["error","output"]})").text;
	CHECK(has(later, "3 entries after #57"));
	CHECK_FALSE(has(later, "problem 29"));
	CHECK(has(later, "problem 30"));
	const std::string matched = run(tools, "logs", R"({"match":"problem 7 of"})").text;
	CHECK(has(matched, "1 entry, the last number is #60.\n#13 error: problem 7 of\nthe game"));
	const std::string none = run(tools, "logs", R"({"match":"PROBLEM"})").text;
	CHECK(none.ends_with("No errors or warnings with this `match`, the last number is #60."));
	const std::string unmatched = run(tools, "logs", R"({"after":60,"kinds":["output"],"match":"never"})").text;
	CHECK_MESSAGE(unmatched.ends_with("No lines of output with this `match` after #60, the last number is #60."), unmatched);
	CHECK(run(tools, "logs", R"({"after":60,"kinds":["output","warning","error"]})").text.ends_with(" No entries after #60, the last number is #60."));
}

TEST_CASE("logs waits for an entry that has the text, and no longer") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	game.add("old");
	std::thread printer([&game] {
		comes_true([&game] { return game.log_calls > 1; });
		game.add("other");
		comes_true([&game, seen = game.log_calls.load()] { return game.log_calls > seen + 1; });
		game.add("wanted");
	});
	const auto began = std::chrono::steady_clock::now();
	const std::string text = run(tools, "logs", R"({"after":1,"match":"wanted","wait_s":50})").text;
	printer.join();
	CHECK(has(text, "#3 error: wanted"));
	CHECK_FALSE(has(text, "other"));
	CHECK(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(HUNG_MS));
	// A client that no longer waits ends the call.
	Interest gone;
	gone.end();
	const auto left = std::chrono::steady_clock::now();
	run(tools, "logs", R"({"after":3,"wait_s":50})", gone);
	CHECK(std::chrono::steady_clock::now() - left < std::chrono::milliseconds(HUNG_MS));
}

TEST_CASE("a call that may not wait asks a game that hangs only once") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	game.state = "not_answering";
	CHECK(has(run(tools, "session", R"({"action":"status"})").text, "main-0001: not_answering"));
	CHECK(game.status_calls == 1);
	CHECK(has(run(tools, "logs", "{}").text, "main-0001: not_answering"));
	CHECK(game.status_calls == 2);
	CHECK(game.log_calls == 1);
}

TEST_CASE("logs that may wait also waits for a game that is slow to connect or to answer") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	game.add("wanted");
	// Each is longer than a call that may not wait gives the game: 2 s for a connection, 5 s for an answer.
	constexpr std::chrono::milliseconds FULL(2'500);
	game.first_log_ms = 5'500;
	std::vector<std::unique_ptr<LocalClient>> others;
	for (std::size_t count = 0; count < LocalSocket::MOST_CONNECTIONS; ++count) {
		others.push_back(LocalClient::connect(game.session.address, HUNG_MS));
		REQUIRE(others.back() != nullptr);
	}
	std::thread leaving([&others, FULL] {
		std::this_thread::sleep_for(FULL);
		others.clear();
	});
	const ToolAnswer answer = run(tools, "logs", R"({"match":"wanted","wait_s":50})");
	leaving.join();
	CHECK_MESSAGE(has(answer.text, "#1 error: wanted"), answer.text);
	CHECK_FALSE(answer.is_error);
}

TEST_CASE("logs waits for the end of a game that crashed, and says so where it does not come") {
	const World world;
	FakeGame game(world, "main-0001");
	game.session.log_file = world.path + "/godot.log";
	REQUIRE(write_private_file(game.session.log_file, "The name of this game is main-0001.\nCrashHandlerException: Program crashed with signal 4\n[1] main\n-- END OF C++ BACKTRACE --\n"));
	REQUIRE(write_session(game.folder, game.session));
	game.state = "crashed";
	game.add("CrashHandlerException: Program crashed with signal 4");
	Tools::Options options = world.options();
	options.quit_ms = 50;
	Tools tools(std::move(options));
	const std::string still = run(tools, "logs", R"({"match":"CrashHandler"})").text;
	CHECK_MESSAGE(still.starts_with("main-0001: crashed, "), still);
	CHECK(has(still, ", and the engine still writes its report. 1 entry"));
	// Its end comes late, but while the call waits.
	const int asked = game.status_calls;
	std::thread end([&game, asked] {
		comes_true([&game, asked] { return game.status_calls > asked + 2; });
		game.desk.reset();
	});
	const std::string whole = run(tools, "logs", R"({"match":"CrashHandler","wait_s":50})").text;
	end.join();
	CHECK_MESSAGE(has(whole, "It ended during this call. 1 entry in its log file."), whole);
	CHECK(has(whole, "-- END OF C++ BACKTRACE --"));
}

TEST_CASE("a step that nobody waits for any more ends its call") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools::Options options = world.options();
	options.allows_hold = true;
	Tools tools(std::move(options));
	Interest interest;
	std::thread client([&] {
		comes_true([&game] { return game.steps > 0; });
		interest.end();
	});
	const auto began = std::chrono::steady_clock::now();
	CHECK(run(tools, "session", R"({"action":"step","frames":600})", interest).is_error);
	client.join();
	CHECK(game.steps == 1);
	CHECK(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(HUNG_MS));
}

TEST_CASE("the log of an ended game is read from its file, without what is private") {
	const World world;
	Tools tools(world.options());
	Session session;
	session.id = "main-0001";
	session.process_id = 1;
	session.project = world.path + "/game";
	session.log_file = world.path + "/godot.log";
	REQUIRE(write_private_file(session.log_file, "The name of this game is main-0001.\nERROR: bad " + session.project + "/a.gd by someone@example.com\n   at: f (a.cpp:1)\n"));
	REQUIRE(end_session(private_subfolder(world.path, "sessions"), session, now_s()));
	const std::string text = run(tools, "logs", R"({"game":"main-0001","after":9})").text;
	CHECK(text.starts_with("main-0001: ended "));
	CHECK(has(text, "error: bad res://a.gd by <email>"));
	CHECK(has(text, "2 paths or private values were rewritten."));
	CHECK(has(text, "`after` has no effect"));
	// The file cannot tell an error that the game printed itself, so an answer without output says so.
	CHECK(has(text, "In this file, the text of printerr counts as \"output\"."));
	CHECK_FALSE(has(run(tools, "logs", R"({"game":"main-0001","kinds":["error","output"]})").text, "printerr"));
	std::error_code ignored;
	std::filesystem::remove(path_of(session.log_file), ignored);
	CHECK(run(tools, "logs", R"({"game":"main-0001"})").text.starts_with("not_found: "));
}

TEST_CASE("a watch for each run begins in every game that is found, and each status tells of it until its end") {
	const World world;
	Tools tools(world.options());
	const std::string status = R"({"action":"status"})";
	const std::string kept = R"({"action":"watch","name":"budget","on":"budget","each_run":true})";
	const ToolAnswer none = run(tools, "figures", kept);
	CHECK_MESSAGE((!none.is_error && none.text.ends_with(" No game runs now.")), none.text);
	FakeGame one(world, "main-0001");
	CHECK(has(run(tools, "session", status).text, "\n  1 broken of budget. Kept watch \"budget\", `each_run`: end it with `unwatch`."));
	// A game that an agent reaches with another tool has it too, and only once.
	FakeGame two(world, "main-0002");
	run(tools, "inspect", R"({"view":"tree","game":"main-0002"})");
	CHECK_FALSE(two.client_of("budget").empty());
	CHECK(has(run(tools, "session", status).text, "main-0002: running"));
	CHECK(one.begins == 1);
	CHECK(two.begins == 1);
	CHECK(run(tools, "figures", R"({"action":"watch","name":"budget","game":"main-0001","when":"fps < 9"})").text.starts_with("bad_value: The watch budget is kept"));
	const std::string over = run(tools, "figures", R"({"action":"unwatch","name":"budget"})").text;
	CHECK_MESSAGE(has(over, "2 watches ended in the games that run."), over);
	CHECK(one.client_of("budget").empty());
	CHECK_FALSE(has(run(tools, "session", status).text, "Kept watch"));
	CHECK(one.begins == 1);
}

TEST_CASE("a watch for each run that no game takes is not kept, and one that a later game refuses says why") {
	const World world;
	Tools tools(world.options());
	const std::string kept = R"({"action":"watch","name":"budget","on":"budget","each_run":true})";
	CHECK(run(tools, "figures", R"({"action":"watch","name":"a b","on":"budget","each_run":true})").text.starts_with("bad_value: Give `name`"));
	CHECK(run(tools, "figures", R"({"action":"watch","name":"a","on":"budget","each_run":true,"run_s":60})").is_error);
	CHECK(run(tools, "figures", R"({"action":"events","name":"a","each_run":true})").is_error);
	FakeGame one(world, "main-0001");
	one.refuse("This project has no budget.");
	CHECK(run(tools, "figures", kept).text == "bad_value: This project has no budget.");
	CHECK_FALSE(has(run(tools, "session", R"({"action":"status"})").text, "Kept watch"));
	one.refuse("");
	CHECK(has(run(tools, "figures", kept).text, "\nmain-0001: it runs there now."));
	FakeGame two(world, "main-0002");
	two.refuse("This project has no budget.");
	const std::string text = run(tools, "session", R"({"action":"status","game":"main-0002"})").text;
	CHECK_MESSAGE(has(text, "\n  The watch budget did not begin in this game: This project has no budget. Kept watch"), text);
	// A call soon after it does not ask again.
	run(tools, "session", R"({"action":"status"})");
	CHECK(two.begins == 1);
}

TEST_CASE("a verdict that nobody knows is never told as one") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	const auto status = [&tools] { return run(tools, "session", R"({"action":"status"})").text; };
	run(tools, "figures", R"({"action":"watch","name":"budget","on":"budget","each_run":true})");
	game.knows_runs = false;
	CHECK(has(status(), "\n  Not known: the addon of this game is older than this server."));
	game.state = "not_answering";
	game.is_silent = true;
	CHECK(has(status(), "\n  Not known now: the main thread does not answer. Kept watch"));
	game.state = "running";
	game.is_silent = false;
	game.knows_runs = true;
	const std::string client = game.client_of("budget");
	REQUIRE_FALSE(client.empty());
	// The game forgot it, and gets it again.
	{
		const std::lock_guard lock(game.watches_mutex);
		game.watches.clear();
	}
	CHECK(has(status(), "Not known: the game has lost this watch."));
	const auto ended = [&](std::vector<RunVerdict> verdicts) {
		Session session = game.session;
		session.verdicts = std::move(verdicts);
		REQUIRE(end_session(game.folder, session, now_s()));
		return status();
	};
	CHECK(has(ended({ { client, "budget", "2 broken of Hello." } }), "\n  2 broken of Hello. Kept watch"));
	// Those of another agent and of another watch are not this one.
	const std::string text = ended({ { "other", "budget", "3 broken." }, { client, "low", "4 broken." } });
	CHECK_FALSE(has(text, "broken"));
}

TEST_CASE("stop asks for the verdict before the end, and no longer than a second") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools::Options options = world.options();
	options.quit_ms = 50;
	options.allows_hold = true;
	Tools tools(std::move(options));
	run(tools, "figures", R"({"action":"watch","name":"budget","on":"budget","each_run":true})");
	const int asked = game.status_calls;
	game.state_ms = 1'500;
	const auto began = std::chrono::steady_clock::now();
	// The fake game does not quit, and nothing ends it.
	CHECK(run(tools, "session", R"({"action":"stop"})").is_error);
	CHECK(std::chrono::steady_clock::now() - began >= std::chrono::milliseconds(KeptWatches::VERDICT_MS));
	CHECK(game.status_calls == asked + 1);
	REQUIRE(end_session(game.folder, game.session, now_s()));
	CHECK(has(run(tools, "session", R"({"action":"status"})").text, "\n  Not known: the game did not answer before its end. Kept watch"));
}

TEST_CASE("a game that a person started is neither held nor ended without the right for it") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools tools(world.options());
	for (const char *action : { "pause", "resume", "step", "stop" }) {
		const ToolAnswer answer = run(tools, "session", std::string(R"({"action":")") + action + "\"}");
		CHECK_MESSAGE(answer.is_error, action);
		CHECK_MESSAGE(answer.text.starts_with("not_allowed: "), answer.text);
		CHECK(has(answer.text, "--allow-hold"));
	}
	CHECK(game.steps == 0);
	CHECK(game.stops == 0);
	CHECK_FALSE(run(tools, "logs", "{}").is_error);
}

TEST_CASE("a game that this program did not start is only asked to stop") {
	const World world;
	FakeGame game(world, "main-0001");
	Tools::Options options = world.options();
	options.quit_ms = 50;
	options.allows_hold = true;
	Tools tools(std::move(options));
	// The fake game is this process, so an end by force would end the tests.
	const ToolAnswer answer = run(tools, "session", R"({"action":"stop"})");
	CHECK(game.stops == 1);
	CHECK(answer.is_error);
	CHECK(has(answer.text, "still runs"));
}

TEST_CASE("a call to stop does not wait for another one longer than its own time") {
	const World world;
	FakeGame game(world, "main-0001");
	GameReply problem;
	std::unique_ptr<GameLink> link = GameLink::open(game.session, "test", {}, problem);
	REQUIRE_MESSAGE(link != nullptr, problem.text);
	Lifeline lifeline(std::move(link));
	game.state_ms = 1'000;
	std::thread other([&] { lifeline.ask_state(Interest()); });
	REQUIRE(comes_true([&] { return game.status_calls == 1; }));
	CHECK(lifeline.ask_to_stop(50, Interest()).code == gubbins::remote::code::NOT_ANSWERING);
	CHECK(game.stops == 0);
	other.join();
	CHECK(lifeline.ask_to_stop(50, Interest()).is_good());
	CHECK(game.stops == 1);
}

TEST_CASE("stop gives a game no less than the shortest time to quit") {
	const World world;
	const FakeGame game(world, "main-0001");
	Tools::Options options = world.options();
	options.quit_ms = 1'500;
	options.allows_hold = true;
	Tools tools(std::move(options));
	const auto began = std::chrono::steady_clock::now();
	CHECK(has(run(tools, "session", R"({"action":"stop","wait_s":1})").text, "still runs after "));
	CHECK(std::chrono::steady_clock::now() - began >= std::chrono::milliseconds(1'500));
}

TEST_CASE("a game that quits late has the time that the call gives it") {
	const World world;
	std::error_code error;
	ChildProcess::Start start;
	start.command = { text_of(std::filesystem::absolute(path_of(command_line().front()), error)), CHILD_ARGUMENT, "sleep" };
	start.folder = world.path;
	start.output = world.path + "/child.txt";
	std::string problem;
	const auto process = ChildProcess::start(start, problem);
	REQUIRE_MESSAGE(process != nullptr, problem);
	std::string printed;
	REQUIRE(comes_true([&] { return (printed = read_file_end(start.output, 100).value_or(FileEnd()).text).find('\n') != std::string::npos; }));
	FakeGame game(world, "main-0001");
	game.session.process_id = std::stoll(printed.substr(3));
	game.session.process_start = process_start(game.session.process_id).value_or(0);
	REQUIRE(write_session(game.folder, game.session));
	Tools::Options options = world.options();
	options.quit_ms = 50;
	options.allows_hold = true;
	Tools tools(std::move(options));
	CHECK(has(run(tools, "session", R"({"action":"stop"})").text, "still runs after "));
	std::thread quitting([&] {
		comes_true([&game] { return game.stops == 2; });
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
		process->end_all();
	});
	const ToolAnswer answer = run(tools, "session", R"({"action":"stop","wait_s":50})");
	quitting.join();
	CHECK_MESSAGE(answer.text == "main-0001: ended. To read its logs, pass this id as `game`.", answer.text);
}

TEST_CASE("records are compared after their games ended, and a missing one is told") {
	const World world;
	Tools tools(world.options());
	const std::string sessions = private_subfolder(world.path, "sessions");
	const std::string runs = private_subfolder(world.path, "runs");
	const auto end_with = [&](const std::string &id, double last) {
		Session session;
		session.id = id;
		session.project = world.path + "/game";
		REQUIRE(end_session(sessions, session, now_s() - 40));
		ValueRecord record({ { "Boat", "speed" } }, 2);
		for (const double speed : { 1.0, last }) {
			record.begin_step(1);
			record.set_rate(60);
			record.set(0, { ValueKind::NUMBER, { speed } });
		}
		REQUIRE(keep_run(runs, id, record));
	};
	end_with("main-0001", 2.0);
	end_with("main-0002", 3.0);
	const std::string call = R"({"action":"compare","game":"main-0001","with":"main-0002"})";
	const std::string text = run(tools, "watch", call).text;
	CHECK_MESSAGE(has(text, "the first difference is at step 2, in 1 of 1 value"), text);
	for (const char *id : { "main-0001", "main-0002" }) {
		const std::string begins = " " + std::string(id) + " ended ";
		REQUIRE_MESSAGE(has(text, begins), text);
		const std::string rest = text.substr(text.find(begins) + begins.size());
		CHECK_MESSAGE(has(rest, " ago. Its record is from its file."), text);
		// On a busy machine more than those 40 seconds pass.
		const int since = std::atoi(rest.c_str());
		CHECK_MESSAGE((rest.starts_with(std::to_string(since) + " s ago") && since >= 40), text);
	}
	CHECK(has(text, "2: 2 | 3"));
	forget_run(runs, "main-0002");
	const ToolAnswer gone = run(tools, "watch", call);
	CHECK(gone.is_error);
	CHECK_MESSAGE(gone.text.starts_with("not_found: main-0002 ended, and left no record that this server can read."), gone.text);
}

TEST_CASE("a start that fails says why, and shows the end of the output") {
	const World world;
	Tools unknown(world.options());
	CHECK(run(unknown, "session", R"({"action":"start"})").text.starts_with("start_failed: Godot is not known."));
	std::error_code error;
	const std::string self = text_of(std::filesystem::absolute(path_of(command_line().front()), error));
	Tools tools(world.options({ self, CHILD_ARGUMENT, "print" }));
	CHECK(run(tools, "session", R"({"action":"start","scene":"--script"})").text.starts_with("bad_value: "));
	CHECK(run(tools, "session", R"({"action":"start","scene":"res://none.tscn"})").text.starts_with("not_found: "));
	const ToolAnswer answer = run(tools, "session", R"({"action":"start","headless":true,"args":["--level","two words"]})");
	CHECK(answer.is_error);
	CHECK(has(answer.text, "start_failed: The game ended before it opened its link (exit code 7)."));
	std::string text = answer.text;
	std::erase(text, '\r');
	CHECK(has(text, "\n<--path>\n<res://>\n<--headless>\n<-->\n<--level>\n<two words>\n"));
}

namespace {

/// A game that this program starts and that never opens a link by itself: the test program, which prints its id and sleeps.
struct SlowStart {
	explicit SlowStart(const World &world, const std::string &what = "sleep") : outputs(world.path + "/outputs"), options(world.options({ own_program(), CHILD_ARGUMENT, what })) {
		options.quit_ms = 50;
	}
	static std::string own_program() {
		std::error_code error;
		return text_of(std::filesystem::absolute(path_of(command_line().front()), error));
	}
	/// The one-time value of the game, which names its output file.
	std::string value() const {
		const std::vector<std::filesystem::path> files = files_in(outputs);
		REQUIRE(files.size() == 1);
		return text_of(files.front().stem());
	}
	std::int64_t process_id() const {
		std::string printed;
		REQUIRE(comes_true([&] { return (printed = read_file_end(outputs + "/" + value() + ".log", 100).value_or(FileEnd()).text).find('\n') != std::string::npos; }));
		return std::stoll(printed.substr(3));
	}
	const std::string outputs;
	Tools::Options options;
};

} // namespace

TEST_CASE("a game that needs longer than its start may wait goes on, and is reached by its first name") {
	const World world;
	SlowStart slow(world);
	Tools tools(std::move(slow.options));
	const ToolAnswer answer = run(tools, "session", R"({"action":"start","wait_s":1})");
	CHECK_FALSE(answer.is_error);
	CHECK_MESSAGE((answer.text.starts_with("starting-") && has(answer.text, "It has not opened its Pitwall link yet.") && has(answer.text, "It goes on.")), answer.text);
	const std::string name = answer.text.substr(0, answer.text.find(':'));
	const std::int64_t process_id = slow.process_id();
	const std::string listed = run(tools, "session", R"({"action":"status"})").text;
	CHECK_MESSAGE((has(listed, "No running game") && has(listed, " 1 game starts.") && has(listed, name + ": starting for ") && has(listed, "id " + std::to_string(process_id))), listed);
	const std::string refused = run(tools, "logs", "{}").text;
	CHECK_MESSAGE(refused.starts_with("starting: " + name), refused);

	FakeGame game(world, "main-0001");
	game.state = "not_answering";
	game.is_silent = true;
	game.session.process_id = process_id;
	game.session.process_start = process_start(process_id).value_or(0);
	game.session.starter = slow.value();
	REQUIRE(write_session(game.folder, game.session));
	const std::string wait = R"({"action":"status","game":")" + name + R"(","wait_s":)";
	const std::string loads = run(tools, "session", wait + "2}").text;
	// A game that loads does not end the wait as one that hangs would.
	CHECK_MESSAGE((has(loads, "main-0001: not_answering") && has(loads, "It has not come to its first frame yet.") && has(loads, "Waited 2 of 2 s.")), loads);
	std::thread loaded([&] {
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		game.is_silent = false;
		game.state = "running";
	});
	const std::string ready = run(tools, "session", wait + "50}").text;
	loaded.join();
	CHECK_MESSAGE((has(ready, "main-0001: running") && has(ready, " by this server") && !has(ready, "first frame") && !has(ready, "Waited 50 ")), ready);
	const std::string stopped = run(tools, "session", R"({"action":"stop","game":")" + name + "\"}").text;
	CHECK_MESSAGE(stopped.starts_with("main-0001: did not quit"), stopped);
	CHECK(game.stops == 1);
	CHECK(comes_true([&] { return !process_start(process_id).has_value(); }));
}

TEST_CASE("output without a line end is not shown, and is not taken for none") {
	const World world;
	SlowStart slow(world, "dots");
	Tools tools(std::move(slow.options));
	const std::string text = run(tools, "session", R"({"action":"start","wait_s":1})").text;
	CHECK_MESSAGE(has(text, "The end of its output has no whole line, so it is not shown."), text);
}

TEST_CASE("a start that takes longer than the limit of its call is ended") {
	const World world;
	SlowStart slow(world);
	Tools tools(std::move(slow.options));
	const ToolAnswer answer = run(tools, "session", R"({"action":"start","limit_s":1})");
	CHECK(answer.is_error);
	CHECK_MESSAGE(answer.text.starts_with("start_failed: The game did not open its link in 1 s, the limit of this start, and was ended."), answer.text);
	const std::int64_t process_id = slow.process_id();
	CHECK(comes_true([&] { return !process_start(process_id).has_value(); }));
}

TEST_CASE("a start that failed after its answer is told, and stop ends one that goes on") {
	const World world;
	SlowStart slow(world);
	Tools tools(std::move(slow.options));
	const std::string name = run(tools, "session", R"({"action":"start","wait_s":1,"limit_s":2})").text.substr(0, 13);
	const std::string failed = run(tools, "session", R"({"action":"status","wait_s":50})").text;
	CHECK_MESSAGE(has(failed, "Did not start:\n" + name + ": The game did not open its link in 2 s"), failed);
	CHECK(run(tools, "logs", R"({"game":")" + name + "\"}").text.starts_with("start_failed: " + name));
	std::filesystem::remove_all(path_of(slow.outputs));
	std::filesystem::create_directories(path_of(slow.outputs));
	run(tools, "session", R"({"action":"start","wait_s":1})");
	const std::int64_t process_id = slow.process_id();
	const std::string stopped = run(tools, "session", R"({"action":"stop"})").text;
	CHECK_MESSAGE(has(stopped, ": The game was ended before it opened its link."), stopped);
	CHECK(comes_true([&] { return !process_start(process_id).has_value(); }));
}

TEST_CASE("a game that still starts ends with this program, and with a call that nobody waits for") {
	const World world;
	std::int64_t process_id = 0;
	{
		SlowStart slow(world);
		Tools tools(std::move(slow.options));
		run(tools, "session", R"({"action":"start","wait_s":1})");
		process_id = slow.process_id();
		CHECK(process_start(process_id).has_value());
	}
	CHECK(comes_true([&] { return !process_start(process_id).has_value(); }));
	const World other;
	SlowStart slow(other);
	Tools tools(std::move(slow.options));
	Interest gone;
	std::thread leaving([&] {
		process_id = 0;
		comes_true([&] { return !files_in(slow.outputs).empty(); });
		process_id = slow.process_id();
		gone.end();
	});
	CHECK(run(tools, "session", R"({"action":"start"})", gone).is_error);
	leaving.join();
	CHECK(comes_true([&] { return !process_start(process_id).has_value(); }));
}
