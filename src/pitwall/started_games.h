#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "pitwall/game_finder.h"
#include "pitwall/game_link.h"
#include "pitwall/mcp_server.h"
#include "pitwall/platform/child_process.h"

namespace gubbins::pitwall {

/// A game that this program started. It ends with this program, because it watches `lifeline`.
struct StartedGame {
	/// The one-time value that the game writes into its session file.
	std::string value;
	/// The file that has all its output.
	std::string output;
	/// The program that started the game: the game itself, or one that stands between, as Godot's console program does.
	std::unique_ptr<ChildProcess> process;
	/// The game itself, where the system lets this program read its exit code.
	std::unique_ptr<HeldProcess> game;
	/// Open for as long as this program lives.
	std::unique_ptr<GameLink> lifeline;
	/// Held by the call that asks through the lifeline.
	std::timed_mutex lifeline_mutex;
	/// This program ended the game by force, or only the program that started it. The system's code for that says nothing
	/// about the game.
	std::atomic<bool> was_forced{ false };
	std::atomic<bool> was_starter_forced{ false };
	/// The bytes at the start of `output` that are gone. The watcher's.
	std::uint64_t output_cut = 0;

	/// Asks the game to quit, again and again for `timeout_ms` while its main thread does not answer. It goes through the
	/// lifeline, so calls that have all other connections of the game do not stand in its way. The time includes the wait
	/// for another call that asks the same.
	GameReply ask_to_stop(std::int64_t timeout_ms, const Interest &interest);
	/// What the game gave at its end, from the game itself where that is possible. The program that started it may end
	/// much later. Nothing while the game runs, or after force.
	std::optional<std::int64_t> exit_code() const;
};

/// The games that this program started.
class StartedGames {
public:
	/// The size at which the start of an output file is cut off, and what stays of it.
	static constexpr std::uint64_t MOST_OUTPUT_BYTES = std::uint64_t{ 8 } << 20;
	static constexpr std::size_t KEPT_OUTPUT_BYTES = std::size_t{ 1 } << 20;

	/// `folder` is the private folder of the link. `client` names this program. `engine` is
	/// Godot, or a command that starts it, whose arguments follow. Empty where neither is known.
	StartedGames(const GameFinder &finder, const std::string &folder, std::string client, std::vector<std::string> engine);
	~StartedGames();
	StartedGames(const StartedGames &) = delete;
	StartedGames &operator=(const StartedGames &) = delete;

	struct Request {
		std::string scene;
		bool headless = false;
		/// The window comes to the front and has the focus, and the game has sound.
		bool in_front = false;
		/// The game stands still before its first physics step.
		bool held = false;
		/// Each frame is one physics step long in the game, and nothing waits for real time.
		bool has_fixed_time = false;
		/// For the engine's global random numbers.
		std::optional<std::int64_t> seed;
		/// For the game, never for the engine.
		std::vector<std::string> arguments;
	};
	struct Result {
		/// The game with its open link, or nothing with the reason.
		std::optional<remote::Session> session;
		std::string problem;
		/// The end of what the game wrote before it failed.
		std::string output;
	};
	/// Starts a game and waits until its link is open, it ends, `timeout_ms` is over, or nobody wants the answer. A game
	/// whose link does not open is ended.
	Result start(const Request &request, std::int64_t timeout_ms, const Interest &interest);

	/// The game of this session, or null for one that this program did not start.
	std::shared_ptr<StartedGame> find(const remote::Session &session) const;
	/// The file with the output of a game that this program or an earlier one started, or empty.
	std::string output_of(const remote::Session &session) const;

private:
	std::string output_file(const std::string &value) const;
	/// Waits for the session file with `value`.
	std::optional<remote::Session> wait_for_session(StartedGame &game, std::int64_t timeout_ms, const Interest &interest) const;
	/// Until the end of this program: keeps the output files small.
	void watch();

	const GameFinder &finder_;
	std::string outputs_;
	std::string client_;
	std::vector<std::string> engine_;

	mutable std::mutex mutex_;
	std::vector<std::shared_ptr<StartedGame>> games_;
	Interest watch_ends_;
	/// Runs from the first start on.
	std::thread watcher_;
};

} // namespace gubbins::pitwall
