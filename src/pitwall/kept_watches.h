#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "modules/remote/logic/watch_limits.h"
#include "pitwall/game_link.h"
#include "pitwall/held_links.h"
#include "pitwall/watch_runs.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// The watches that the agent gave once for every game of the project (`each_run`). This program begins each in every game that it
/// starts or finds, and tells what it says of that run, until the agent ends it or this program ends. The games do the watching.
/// Several calls use it at once.
class KeptWatches {
public:
	/// As many as a game that nobody set otherwise takes from an agent.
	static constexpr auto MOST = static_cast<std::size_t>(remote::WatchLimits::range(remote::WatchLimit::WATCHES).usual);
	/// How long a game may take to tell its verdict before it is asked to quit.
	static constexpr std::int64_t VERDICT_MS = 1'000;
	/// How soon a game that did not begin a watch is asked again. Its own figures can come after its first frame.
	static constexpr std::chrono::milliseconds TRY_AGAIN{ 5'000 };

	/// `client` names this program.
	KeptWatches(std::string client, HeldLinks &links, std::chrono::milliseconds try_again = TRY_AGAIN) : client_(std::move(client)), links_(links), runs_(try_again) {}

	/// How a watch began in one game.
	struct Begun {
		std::string game;
		/// The game's reason where it did not, as its answer has it, or empty.
		std::string code;
		std::string problem;
		/// The game cannot take this watch, which another try does not change.
		bool is_refused = false;
		/// The key that the person presses for it, or empty.
		std::string key;
	};
	/// Begins the watch `name` with `arguments`, those of the game's call `watch_on`, in each of `games`, and keeps it. It takes the
	/// place of an earlier one with its name. Where games refuse it and it begins in none, nothing is kept and `is_kept` is false.
	std::vector<Begun> keep(const std::string &name, std::string arguments, const std::vector<remote::Session> &games, const Interest &interest, bool &is_kept);
	bool has(std::string_view name) const;
	bool is_empty() const;
	bool is_full() const;

	struct Ended {
		std::int64_t count = 0;
		/// The ids of the games that did not answer. There the kept ones end with a later call.
		std::vector<std::string> silent;
	};
	/// Forgets the watch `name`, or each one for no name, and ends the watches of that name in every game.
	Ended end(const std::string &name, const Interest &interest);
	/// Whether an ended watch `name` may still run in the game `id`, which did not answer.
	bool still_ends(const std::string &id, const std::string &name) const;

	/// Begins in each of these running games the watches that it does not have yet, and ends there what the agent ended. All games are
	/// asked at once, so several that hang take no longer than one.
	void begin_in(const std::vector<remote::Session> &games, const Interest &interest);
	/// The same in a game that has just come to its first frame, whatever it answered before.
	void begin_at_first_frame(const remote::Session &game, const Interest &interest);
	/// What a game answered to a call `watch_off` of the agent for `name`, or for all watches for no name.
	void note_ended(const std::string &id, const std::string &name, const GameReply &answer);
	/// What the call `status` of a game is asked, so that it also tells of these watches.
	KeptQuestion question() const;
	/// A line for each watch, from the answer of a running game to `question`. Each begins with a line end.
	std::string lines(const remote::Session &game, const KeptQuestion &question, const GameReply &answer);

	/// What a game said just before it was asked to quit.
	struct Last {
		KeptQuestion question;
		GameReply answer;
	};
	/// Asks a game for its verdicts before its end. It may end by force, and then it writes none. Nothing where no watch is for it.
	std::optional<Last> ask_before_end(const remote::Session &game, const Interest &interest) const;
	/// The game ended after it said `last`.
	void set_last(const remote::Session &game, const Last &last);
	/// A line for each watch that was for the game, which ended.
	std::string ended_lines(const remote::Session &game) const;

private:
	/// Brings a game to what the agent wants. Under `orders_`, which may be shared.
	void settle(const remote::Session &game, const Interest &interest, WatchRuns::BeginsAt begins);
	/// Whether `settle` has something to ask of the game.
	bool has_work(const std::string &id) const;
	std::vector<KeptWatch> due_in(const std::string &id) const;
	/// Ends the watches `name`, or all for no name, in a game whose connection this call has.
	GameReply end_in(HeldLinks::Held &held, const std::string &name, const Interest &interest);

	const std::string client_;
	HeldLinks &links_;
	/// Alone for a new order of the agent, and shared by the calls that carry out the orders. So none of them begins a watch that the agent
	/// ends or replaces at that time. Taken before the mutex of a connection.
	std::shared_mutex orders_;
	/// For what follows. Nobody asks a game under it.
	mutable std::mutex mutex_;
	std::vector<KeptWatch> watches_;
	WatchRuns runs_;
	std::int64_t last_number_ = 0;
};

} // namespace gubbins::pitwall
