#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "pitwall/game_link.h"

namespace gubbins::pitwall {

/// A watch that the agent gave once for every game.
struct KeptWatch {
	std::string name;
	/// Those of the game's call `watch_on`.
	std::string arguments;
	/// Another one for each call of the agent.
	std::int64_t number = 0;
};

/// A question for what the kept watches say, and when it was asked: a watch that began later is not in its answer.
struct KeptQuestion {
	std::string arguments;
	std::chrono::steady_clock::time_point asked;
};

/// What is known of the kept watches in each game, and what an answer says of it. Nothing here asks a game. One thread uses it at once.
class WatchRuns {
public:
	using Clock = std::chrono::steady_clock;

	/// `try_again` is how soon a game that did not do what it was asked is asked again.
	explicit WatchRuns(std::chrono::milliseconds try_again) : try_again_(try_again) {}

	/// Whether `watch` has to begin in the game `id` now.
	bool is_due(const std::string &id, const KeptWatch &watch) const;
	/// The names whose watch the agent ended, and which still have to end in the game `id`. With `due_only`, those to ask for now.
	std::vector<std::string> names_to_end(const std::string &id, bool due_only) const;

	/// The game `id` can now do what it did not do before, so it is asked again at once.
	void try_now(const std::string &id);
	enum class BeginsAt : std::uint8_t {
		FIRST_FRAME,
		LATER, ///< The game runs already, and nobody watched it before.
	};
	/// What `game` answered as `watch` was to begin there.
	void set_begun(const remote::Session &game, const KeptWatch &watch, const GameReply &answer, BeginsAt begins);
	/// A watch `name` may run in `game`, and nobody wants it there.
	void set_unwanted(const remote::Session &game, const std::string &name);
	/// The agent ended the watches `name`, or all for no name. They still have to end in each game that may have one.
	void end(const std::string &name);
	/// What the game `id` answered as its watches `name`, or all for no name, were to end.
	void set_ended(const std::string &id, const std::string &name, const GameReply &answer);
	/// What `game` answered to `question` just before its end.
	void set_last(const remote::Session &game, const KeptWatch &watch, const KeptQuestion &question, const GameReply &answer);

	/// What the running game `id` says of `watch` in its answer to `question`.
	std::string told(const std::string &id, const KeptWatch &watch, const KeptQuestion &question, const GameReply &answer);
	/// What is known of `watch` in `game`, which ended, or nothing where it was not for that game. `client` names this program.
	std::optional<std::string> told_at_end(const remote::Session &game, const KeptWatch &watch, std::string_view client) const;

	/// Whether the game did not answer, so that nobody knows if it did what it was asked.
	static bool is_silent(const GameReply &answer);

private:
	enum class State {
		SILENT, ///< The game did not answer as the watch was to begin.
		REFUSED,
		RUNS,
		LOST, ///< The game answered, and had the watch no more.
		UNWANTED, ///< It may run there, and has to end.
	};
	/// A watch in one game.
	struct Run {
		std::string name;
		std::int64_t number = 0;
		State state = State::SILENT;
		/// When the game answered last, or did not.
		Clock::time_point at;
		/// Why it does not run.
		std::string problem;
		/// How long after the start of the game it began, where that was not at its first frame.
		std::optional<std::int64_t> late_s;
		/// What it said just before the end of the game, or why nobody knows it.
		std::optional<std::string> last;
	};
	struct Game {
		remote::Session session;
		std::vector<Run> runs;
	};

	/// The run of the watch `number` in a game, which is not one that nobody wants.
	static auto is_run_of(std::int64_t number) {
		return [number](const Run &run) { return run.number == number && run.state != State::UNWANTED; };
	}
	const Run *find(const std::string &id, std::int64_t number) const;
	Run *find(const std::string &id, std::int64_t number);
	Game &game_of(const remote::Session &session);

	const std::chrono::milliseconds try_again_;
	/// The oldest first.
	std::vector<Game> games_;
};

} // namespace gubbins::pitwall
