#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "modules/remote/logic/session_file.h"
#include "pitwall/game_finder.h"
#include "pitwall/lifeline.h"
#include "pitwall/mcp_server.h"
#include "pitwall/platform/child_process.h"
#include "pitwall/work_meter.h"

namespace gubbins::pitwall {

/// A game that this program started, from the start of its process on. It ends with this program: until its link is open, this
/// program ends it, and after that it watches `lifeline`.
///
/// A thread of its own opens the link and waits for the first frame, so a game may need longer for that than any call waits.
class StartedGame {
public:
	enum class Stage {
		/// The link is not open yet.
		NO_LINK,
		/// `lifeline` is open, and the game has not come to its first frame.
		LOADING,
		/// It came to its first frame, or it ended after its link was open.
		STARTED,
		/// It has ended or was ended before its first frame. `problem` says how.
		FAILED,
	};

	/// `limit` ends a start that takes longer. Without one, nothing does.
	StartedGame(std::string value, std::string output, std::optional<std::chrono::seconds> limit);
	/// Ends a game whose link is not open.
	~StartedGame();
	StartedGame(const StartedGame &) = delete;
	StartedGame &operator=(const StartedGame &) = delete;

	/// What the thread does with a game that came to its first frame, before anyone hears of it. It stops soon after the end of the
	/// interest.
	using OnFirstFrame = std::function<void(const remote::Session &session, const Interest &interest)>;

	/// Starts the program and the thread that opens the link. `client` names this program to the game. Answers false with the reason
	/// in `problem`.
	bool start(ChildProcess::Start program, const GameFinder &finder, std::string client, OnFirstFrame on_first_frame, std::string &problem);

	/// The one-time value that the game writes into its session file.
	const std::string &value() const { return value_; }
	/// The name of the game until its link gives it an id.
	const std::string &start_id() const { return start_id_; }
	/// The file that has all its output.
	const std::string &output() const { return output_; }

	Stage stage() const { return stage_.load(); }
	/// Waits until the game is past the stage `passed`. Answers whether it is so within `timeout_ms` and before the
	/// end of `interest`.
	bool wait_past(Stage passed, std::int64_t timeout_ms, const Interest &interest) const;
	/// Why the start failed. From the stage `FAILED` on.
	const std::string &problem() const { return problem_; }
	/// The game with its open link. Nothing before the stage `LOADING`.
	const std::optional<remote::Session> &session() const { return session_; }
	std::chrono::seconds age() const;
	/// Ends the start: a game without an open link is ended, and nothing waits for the first frame of another. Returns after that.
	void end_start();

	/// Reads what the processes have done. The watcher calls it from time to time.
	void read_work();
	/// What they have done, and how long ago they last had work.
	std::string work_text();

	/// The way to ask the game to quit. From the stage `LOADING` on.
	Lifeline &lifeline() const { return *lifeline_; }
	/// Ends the game itself by force.
	void end_by_force(const remote::Session &session);
	/// Ends the program that started the game, and all that is left with it.
	void end_starter_by_force();
	bool was_forced() const { return was_forced_.load(); }
	bool was_starter_forced() const { return was_starter_forced_.load(); }
	/// What the game gave at its end, from the game itself where that is possible. The program that started it may end
	/// much later. Nothing while the game runs, or after force.
	std::optional<std::int64_t> exit_code() const;
	/// Whether the game and the program that started it are gone.
	bool has_ended() const { return process_->has_ended(); }

	/// An answer said that this game still starts, so its later failure must be told.
	std::atomic<bool> is_announced{ false };
	/// The bytes at the start of `output` that are gone. The watcher's.
	std::uint64_t output_cut = 0;

private:
	using Clock = std::chrono::steady_clock;

	/// Opens the link and waits for the first frame. The thread's.
	void open_link(const GameFinder &finder, const std::string &client, const OnFirstFrame &on_first_frame);
	/// Waits for the session file with `value_`.
	std::optional<remote::Session> wait_for_session(const GameFinder &finder) const;
	/// Asks through the lifeline until the game has come to its first frame. False where the limit is over before.
	bool wait_for_first_frame();
	bool is_over_limit() const { return limit_.has_value() && Clock::now() >= began_ + *limit_; }
	/// ", the limit of this start," with the time before it.
	std::string limit_text() const;

	const std::string value_;
	const std::string start_id_;
	const std::string output_;
	const std::optional<std::chrono::seconds> limit_;
	const Clock::time_point began_ = Clock::now();

	std::atomic<Stage> stage_{ Stage::NO_LINK };
	/// Written by the thread before the stage that has them.
	std::optional<remote::Session> session_;
	std::string problem_;

	/// The program that started the game: the game itself, or one that stands between, as Godot's console program does.
	std::unique_ptr<ChildProcess> process_;
	/// The game itself, where the system lets this program read its exit code.
	std::unique_ptr<HeldProcess> game_;
	/// Open for as long as this object lives.
	std::unique_ptr<Lifeline> lifeline_;
	/// This program ended the game by force, or only the program that started it. The system's code for that says nothing
	/// about the game.
	std::atomic<bool> was_forced_{ false };
	std::atomic<bool> was_starter_forced_{ false };

	std::mutex work_mutex_;
	WorkMeter work_{ began_ };

	Interest start_ends_;
	std::thread opener_;
};

} // namespace gubbins::pitwall
