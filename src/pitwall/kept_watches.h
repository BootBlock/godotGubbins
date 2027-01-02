#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "pitwall/game_link.h"
#include "pitwall/held_links.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// The watches that the agent gave once for every game of the project (`each_run`). This program begins each in every game that it
/// starts or finds, and tells what it says of that run, until the agent ends it or this program ends. The games do the watching.
/// Several calls use it at once.
class KeptWatches {
public:
	/// As many as one game can have for an agent.
	static constexpr std::size_t MOST = 16;
	/// How long a game may take to tell its verdict before it is asked to quit.
	static constexpr std::int64_t VERDICT_MS = 1'000;

	/// `client` names this program.
	KeptWatches(std::string client, HeldLinks &links) : client_(std::move(client)), links_(links) {}

	/// How a watch began in one game.
	struct Begun {
		std::string game;
		/// The game's reason where it did not, as its answer has it, or empty.
		std::string code;
		std::string problem;
		/// The key that the person presses for it, or empty.
		std::string key;
	};
	/// Begins the watch `name` with `arguments`, those of the game's call `watch_on`, in each of `games`, and keeps it. It takes the
	/// place of an earlier one with its name. Where games refuse it and it begins in none, nothing is kept and `is_kept` is false.
	std::vector<Begun> keep(const std::string &name, std::string arguments, const std::vector<remote::Session> &games, const Interest &interest, bool &is_kept);
	bool has(std::string_view name) const;
	bool is_empty() const;
	bool is_full() const;
	/// Forgets the watch `name`, or each one for no name, and ends the watches of that name in every game. Answers how many ended there.
	std::int64_t end(const std::string &name, const Interest &interest);

	/// Begins in a running game each watch that it does not have yet. One that it refused is tried again, but not at once.
	void begin_in(const remote::Session &game, const Interest &interest);
	/// The arguments with which the call `status` of a game also tells of these watches.
	std::string question() const;
	/// A line for each watch, from the answer of a running game to `question`. Each begins with a line end.
	std::string lines(const remote::Session &game, const GameReply &state);
	/// Asks a game for its verdicts before its end. It may end by force, and then it writes none.
	void ask_before_end(const remote::Session &game, const Interest &interest);
	/// A line for each watch that was for the game, which ended.
	std::string ended_lines(const remote::Session &game) const;

private:
	using Clock = std::chrono::steady_clock;

	struct Watch {
		std::string name;
		std::string arguments;
		/// Another one for each call of the agent.
		std::int64_t number = 0;
	};
	/// A watch in one game.
	struct Run {
		std::string name;
		std::int64_t number = 0;
		Clock::time_point tried;
		bool has_begun = false;
		std::string problem;
		/// What it said just before the end of the game, and whether the game was asked and did not answer.
		std::string last;
		bool was_silent = false;
	};
	struct Game {
		remote::Session session;
		std::vector<Run> runs;
	};

	/// Begins `watch` through the connection that is held to `game`.
	Begun begin(const Watch &watch, const remote::Session &game, const Interest &interest);
	/// Under the mutex.
	void set_run(const remote::Session &game, const Watch &watch, const Begun &begun);
	Run &run_of(const remote::Session &game, const Watch &watch);

	const std::string client_;
	HeldLinks &links_;
	mutable std::mutex mutex_;
	std::vector<Watch> watches_;
	/// The oldest first.
	std::vector<Game> games_;
	std::int64_t last_number_ = 0;
};

} // namespace gubbins::pitwall
