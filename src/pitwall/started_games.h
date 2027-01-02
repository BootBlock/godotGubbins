#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "pitwall/game_finder.h"
#include "pitwall/mcp_server.h"
#include "pitwall/started_game.h"

namespace gubbins::pitwall {

/// The games that this program started.
class StartedGames {
public:
	/// The size at which the start of an output file is cut off, and what stays of it.
	static constexpr std::uint64_t MOST_OUTPUT_BYTES = std::uint64_t{ 8 } << 20;
	static constexpr std::size_t KEPT_OUTPUT_BYTES = std::size_t{ 1 } << 20;

	/// `folder` is the private folder of the link. `client` names this program. `engine` is
	/// Godot, or a command that starts it, whose arguments follow. Empty where neither is known.
	/// `on_first_frame` is called for each game, on a thread of its own.
	StartedGames(const GameFinder &finder, const std::string &folder, std::string client, std::vector<std::string> engine, StartedGame::OnFirstFrame on_first_frame);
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
		/// The game, which may still start. Null with the reason in `problem`.
		std::shared_ptr<StartedGame> game;
		std::string problem;
		/// The end of what the game wrote before it failed.
		std::string output;
	};
	/// Starts a game and waits until it has come to its first frame, it ends, or `wait_ms` is over. A game that needs longer goes on.
	/// `limit` ends a game whose start takes longer. A game without a link is also ended where nobody wants
	/// the answer.
	Result start(const Request &request, std::optional<std::chrono::seconds> limit, std::int64_t wait_ms, const Interest &interest);

	/// The game of this session, or null for one that this program did not start.
	std::shared_ptr<StartedGame> find(const remote::Session &session) const;
	/// The game that an answer named `start_id` while it had no id, or null.
	std::shared_ptr<StartedGame> find_start(std::string_view start_id) const;
	/// The games whose link is not open yet, and those whose start failed after an answer had named them, the newest first.
	std::vector<std::shared_ptr<StartedGame>> without_link() const;
	/// The games that have not come to their first frame yet.
	std::vector<std::shared_ptr<StartedGame>> starting() const;
	/// The file with the output of a game that this program or an earlier one started, or empty.
	std::string output_of(const remote::Session &session) const;

private:
	std::string output_file(const std::string &value) const;
	/// Until the end of this program: keeps the output files small, and reads what the games do.
	void watch();

	const GameFinder &finder_;
	std::string outputs_;
	std::string client_;
	std::vector<std::string> engine_;
	const StartedGame::OnFirstFrame on_first_frame_;

	mutable std::mutex mutex_;
	std::vector<std::shared_ptr<StartedGame>> games_;
	Interest watch_ends_;
	/// Runs from the first start on.
	std::thread watcher_;
};

} // namespace gubbins::pitwall
