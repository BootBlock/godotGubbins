#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/redactor.h"
#include "modules/remote/logic/json.h"
#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/recorded_run.h"
#include "modules/remote/logic/rights.h"
#include "modules/remote/logic/session_file.h"
#include "modules/remote/logic/watch_events.h"
#include "modules/remote/logic/watch_limits.h"
#include "pitwall/game_finder.h"
#include "pitwall/game_link.h"
#include "pitwall/held_links.h"
#include "pitwall/kept_watches.h"
#include "pitwall/mcp_server.h"
#include "pitwall/project_scripts.h"
#include "pitwall/reply.h"
#include "pitwall/started_games.h"

namespace gubbins::pitwall {

/// The tools behind the definitions of `tool_definitions.h`. Several calls run at once.
class Tools {
public:
	struct Options {
		Project project;
		/// The private folder of the link.
		std::string folder;
		/// Godot, or a command that starts it (`StartedGames`).
		std::vector<std::string> engine;
		/// How long a game may take to quit. Only a test gives another time.
		std::int64_t quit_ms = 5'000;
		/// What the person allowed beyond reading.
		remote::Rights rights{};
		/// The person allowed a hold on, and the end of, a game that this program did not start.
		bool allows_hold = false;
		/// The definitions have no `start`, so no answer advises one.
		bool read_only = false;
	};
	explicit Tools(Options options);

	/// Runs the tool `name` with arguments that fit its definition.
	ToolAnswer run(const std::string &name, const remote::JsonObject &arguments, const Interest &interest);

private:
	/// A running game with a connection to it.
	struct Reached {
		remote::Session session;
		std::unique_ptr<GameLink> link;
	};
	/// A game that `status` asks. No link: it ended, or `state` says why there is none.
	struct Asked {
		remote::Session session;
		std::unique_ptr<GameLink> link;
		GameReply state;
	};
	/// What `logs` found, before it is written.
	struct Found {
		std::string text;
		std::size_t entries = 0;
		std::int64_t last = 0;
		std::int64_t lost = 0;
		std::int64_t redacted = 0;
	};
	struct LogRequest {
		std::vector<std::string_view> kinds;
		std::string_view match;
		std::int64_t after = 0;
		std::int64_t wait_s = 0;
		std::size_t most_characters = 0;
	};

	ToolAnswer session(const remote::JsonObject &arguments, const Interest &interest);
	ToolAnswer status(std::string_view asked_id, bool with_waits, std::int64_t wait_s, const Interest &interest);
	ToolAnswer start(const remote::JsonObject &arguments, const Interest &interest);
	ToolAnswer stop(std::string_view id, std::optional<std::int64_t> wait_s, const Interest &interest);
	/// `pause`, `resume` or `step`.
	ToolAnswer control_time(const std::string &action, const remote::JsonObject &arguments, const Interest &interest);

	ToolAnswer inspect(const remote::JsonObject &arguments, const Interest &interest);
	ToolAnswer screenshot(const remote::JsonObject &arguments, const Interest &interest);
	/// The answer with the picture of `done`. Its first line is `head`, the sizes and `when`.
	ToolAnswer picture_answer(std::string head, const std::string &when, GameReply &done);

	/// Records values at each physics step, and reads the record.
	ToolAnswer watch(const remote::JsonObject &arguments, const Interest &interest);
	/// The finished record of a game: from the game, or from its file where it ended. Marks `session` as ended where it ends now.
	/// Nothing with the reason in `problem`.
	std::optional<remote::RecordedRun> last_run(remote::Session &session, const Interest &interest, ToolAnswer &problem) const;
	/// Finds the first step at which the records of two games differ.
	ToolAnswer compare(const remote::JsonObject &arguments, const Interest &interest);
	/// Has a held game take inputs, and waits for the end of them. Where nobody waits any more or the time is over, it ends them.
	ToolAnswer input(const remote::JsonObject &arguments, const Interest &interest);

	/// What the rules found in the running game, and the prompts for it.
	ToolAnswer performance(const remote::JsonObject &arguments, const Interest &interest);
	ToolAnswer findings(const Reached &game, const remote::JsonObject &arguments, const Interest &interest, std::size_t most_characters);
	ToolAnswer prompt(const Reached &game, const remote::JsonObject &arguments, const Interest &interest, std::size_t most_characters);

	/// Reads figures, and keeps watches in the game.
	ToolAnswer figures(const remote::JsonObject &arguments, const Interest &interest);
	/// Changes values of the game for a while.
	ToolAnswer experiment(const remote::JsonObject &arguments, const Interest &interest);
	/// Makes a page within the limits of this agent, and counts it. A refusal where nothing is left of them.
	ToolAnswer within_limits(const std::function<ToolAnswer(std::size_t most_characters)> &page);
	/// The arguments of `watch` as the game takes them. With `is_whole_run`, the watch ends with the game.
	std::string watch_arguments(const remote::JsonObject &arguments, bool is_whole_run) const;
	/// Those of `games` that run and came to their first frame, as far as this program knows it.
	std::vector<remote::Session> ready_games(std::vector<remote::Session> games) const;
	/// Gives each of these running games the kept watches that it does not have yet. One that this program starts gets them at its first
	/// frame, and is not asked before it.
	void begin_kept(const std::vector<remote::Session> &games, const Interest &interest);
	/// Ends kept watches, and those with the same name in every game.
	ToolAnswer end_kept(const remote::JsonObject &arguments, const Interest &interest);
	/// Keeps a watch for each game (`each_run`), and begins it in those that run.
	ToolAnswer keep_watch(const remote::JsonObject &arguments, const Interest &interest);
	/// The lines of the kept watches for a game that ended, without what is private.
	std::string kept_lines_of_ended(const remote::Session &session) const;

	ToolAnswer logs(const remote::JsonObject &arguments, const Interest &interest);
	/// Reads the log of a running game into `found`, until an entry fits or `waits_until` comes. A code in the answer says why that stopped.
	GameReply read_running(GameLink &link, const LogRequest &request, std::chrono::steady_clock::time_point waits_until, const Interest &interest, Found &found);
	ToolAnswer ended_logs(const remote::Session &session, const LogRequest &request, std::string_view note);

	/// The game `id`, or the only one that runs, as `GameFinder::pick`. It also knows the name that a game has before its link is open, and
	/// says of such a game that it still starts.
	std::optional<remote::Session> pick(std::string_view id, bool ended_too, ToolAnswer &problem) const;
	/// The id of the game that an answer named `id` before its link was open, or `id` itself.
	std::string known_id(std::string_view id) const;
	/// The game `id` of this server without a link, or without `id` the only one that starts while no other game runs. Else null.
	std::shared_ptr<StartedGame> without_link(std::string_view id) const;
	/// What an answer says of a game without a link: that it starts, what it has done, and the end of its output.
	std::string start_text(StartedGame &game) const;
	std::string output_text(const StartedGame &game, std::size_t most_bytes) const;
	/// The output of a game that has no session, without what is private.
	std::string redacted_output(const std::string &output) const;
	/// A game that ended since `session` was read, with what it wrote at its end.
	remote::Session session_of_ended(const remote::Session &session) const;
	/// The game `id`, or every game of the project.
	std::vector<Asked> games_of(std::string_view id) const;
	/// Asks each running game for its state, with `question` as the arguments of that call. All are asked before one answers, so several that hang take no longer than one.
	void ask_states(std::vector<Asked> &games, const std::string &question, const Interest &interest) const;
	/// The physics frame of each game as a wait began, or nothing for a game that was seen paused: its frames go on without a step of its nodes.
	using StepsBefore = std::map<std::string, std::optional<std::int64_t>>;
	/// Waits `wait_s`, or until one of the games ends, its main thread does not answer, or its start ends. Without a game there is no wait.
	StepsBefore wait_while_all_run(std::string_view id, std::int64_t wait_s, const Interest &interest) const;
	/// Waits until a game whose link closed is gone: the last of its log may come after that. Where only the program that started the game
	/// can tell the exit code, it does so at its own end, so this waits for that too.
	void await_end(const remote::Session &session, const Interest &interest) const;
	/// A connection to the running game `id`, or to the only one. The game gets the kept watches that it does not have yet.
	std::optional<Reached> reach(std::string_view id, ToolAnswer &problem, const Interest &interest);
	/// Whether the agent may hold or end this game: its own, or any with the right for it. Else `problem` says why not.
	bool may_hold(const remote::Session &session, ToolAnswer &problem) const;
	/// The first line of an answer for a running game: its id, state and frame, and what another client did.
	std::string head_of(const remote::Session &session, const GameReply &state) const;
	/// The first line for a game that ended.
	std::string ended_head(const remote::Session &session) const;
	/// What `status` says of a running game. `state` is its answer to `question`.
	std::string described(const remote::Session &session, const KeptQuestion &question, const GameReply &state);

	/// The lines of `status` for the loops that can wait for the frame that something in the game waits for. `waits` is the game's answer
	/// to that call. Empty where nothing waits for a frame, or nobody waits for the answer.
	std::string loops_text(GameLink &link, const GameReply &waits, std::int64_t answers_ms, const Interest &interest);

	/// Rewrites what is personal in a text that this program read itself, as the game does with its own.
	logic::Redactor redactor_for(const remote::Session &session) const;

	GameFinder finder_;
	std::string client_;
	HeldLinks held_links_;
	KeptWatches kept_;
	/// Its threads begin the kept watches, so it goes first.
	StartedGames started_;
	ProjectScripts scripts_;
	Pages pages_;
	/// Under the mutex: what the figures and watches gave, and the limits as the last game told them.
	std::mutex figures_mutex_;
	remote::SpentCharacters spent_;
	std::int64_t answer_characters_ = remote::WatchLimits::range(remote::WatchLimit::ANSWER_CHARACTERS).usual;
	std::int64_t span_characters_ = remote::WatchLimits::range(remote::WatchLimit::SPAN_CHARACTERS).usual;
	std::int64_t quit_ms_;
	remote::Rights rights_;
	bool allows_hold_;
	/// The names of the person and the machine. The folders are each game's own.
	logic::RedactionInputs names_;
};

} // namespace gubbins::pitwall
