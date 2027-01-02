#pragma once

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "child_program.h"
#include "modules/remote/logic/desk.h"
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

namespace gubbins::test {

using namespace gubbins::pitwall;
using namespace gubbins::remote;

inline bool has(const std::string &text, const std::string &part) {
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
									 is_asked_first = is_asked_first || begins == 0;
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
									 if (on_begin) {
										 on_begin();
									 }
									 const std::lock_guard lock(watches_mutex);
									 if (hangs) {
										 return Answer::refusal(gubbins::remote::code::NOT_ANSWERING, "The main thread does not answer.");
									 }
									 if (!refuses.empty()) {
										 return Answer::refusal(gubbins::remote::code::BAD_VALUE, refuses);
									 }
									 watches[std::string(arguments.text("name").value_or(""))] = std::string(arguments.text("client").value_or(""));
									 return Answer{ {}, {}, { { "run_s", std::int64_t{ 120 } }, { "whole_run", arguments.flag("whole_run").value_or(false) } }, {} };
								 },
				nullptr });
		options.calls.push_back({ "watch_off", [this](const JsonObject &arguments) {
									 ++ends;
									 const std::string name(arguments.text("name").value_or(""));
									 const std::lock_guard lock(watches_mutex);
									 if (hangs) {
										 return Answer::refusal(gubbins::remote::code::NOT_ANSWERING, "The main thread does not answer.");
									 }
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
	std::atomic<int> ends{ 0 };
	/// Called before each answer to `watch_on`.
	std::function<void()> on_begin;
	/// Whether `watch_on` and `watch_off` get no answer of the main thread.
	std::atomic<bool> hangs{ false };
	/// Whether a `status` came before the first watch.
	std::atomic<bool> is_asked_first{ false };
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

inline ToolAnswer run(Tools &tools, const std::string &name, const std::string &arguments, const Interest &interest = Interest()) {
	const JsonDocument document = read_json(arguments);
	REQUIRE(document != nullptr);
	return tools.run(name, JsonObject(yyjson_doc_get_root(document.get())), interest);
}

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

} // namespace gubbins::test
