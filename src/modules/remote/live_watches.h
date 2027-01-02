#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/core/object_id.hpp>

#include "core/agent_link.h"
#include "core/figures/live_figures.h"
#include "core/logic/rate_clock.h"
#include "modules/remote/live_watch.h"
#include "modules/remote/long_frame_reader.h"
#include "modules/remote/mark_pictures.h"
#include "modules/remote/logic/log_matches.h"
#include "modules/remote/logic/moment.h"
#include "modules/remote/logic/session_file.h"
#include "modules/remote/logic/watch_events.h"
#include "modules/remote/logic/watch_limits.h"
#include "modules/remote/logic/watch_plan.h"
#include "modules/remote/logic/watch_texts.h"
#include "modules/remote/person_marks.h"

namespace gubbins::remote {

/// The watches of one agent that run for the whole of each game.
struct KeptNames {
	std::string client;
	std::vector<std::string> names;
};

/// The watches of the agents on this game, and the figures that they read. Each agent has its own names, limits and
/// events. While there is no watch and no reading, it holds nothing and no frame calls it. All of it is the main thread's,
/// and its times are the real clock's: a pause, a slow-down and fixed time change none of them.
class LiveWatches : public AgentLink::Holder {
public:
	/// Of all agents together.
	static constexpr std::size_t MOST_WATCHES = 16;
	static constexpr std::int64_t MOST_MEMORY_KIB = 8'192;
	/// The ended watches whose events an agent can still read.
	static constexpr std::size_t MOST_ENDED = 16;

	static LiveWatches &shared();
	/// Shows in the project's settings the highest limits that an agent can set.
	static void declare_settings();

	/// Begins a watch. Answers the reason where it cannot, and then nothing changes.
	std::string begin(const std::string &client, WatchPlan plan);
	/// Ends the watch `name`, or each one for no name. Answers how many ended.
	std::size_t end(const std::string &client, const std::string &name);
	/// Changes limits. Answers the reason where one is refused, and then none changes.
	std::string set_limits(const std::string &client, const std::vector<std::pair<WatchLimit, std::int64_t>> &wanted);
	WatchLimits limits_of(const std::string &client) { return board_of(client).limits; }

	/// Whether the watches of `client`, or only those with `name`, have an event or an end by time that no answer told.
	bool has_news(const std::string &client, const std::string &name) const;
	/// Whether a watch of `client` runs, or one with `name`.
	bool has_running(const std::string &client, const std::string &name) const;
	/// The key that the person presses for the watch `name` of `client`, or empty.
	std::string key_of(const std::string &client, const std::string &name) const;
	/// What the watches of `client` tell now: each, or only `name`, with the new events or only the event `number`. What it
	/// tells is no longer new, unless `marks` is false.
	BoardTold told(const std::string &client, const std::string &name, std::int64_t number, bool marks);
	/// The rows of the watch `name` of `client` in the last 30 s, or of its only one that runs for no name, and what came in
	/// that time. Nothing with the reason in `problem`.
	std::optional<MomentTold> before(const std::string &client, const std::string &name, std::string &problem);
	/// What became of the picture of the event `number`, with the state `NONE` where there is no such event.
	EventPicture picture_of(const std::string &client, std::int64_t number);
	/// What came around the begin of the event `number`. Nothing where it is not kept.
	std::optional<MomentTold> around(const std::string &client, std::int64_t number);
	/// A line for each watch that runs, of every agent, as `line` writes it, without those of `except`.
	std::vector<std::string> lines(std::string (*line)(const WatchTold &, std::int64_t) = &watch_line, const KeptNames &except = {});
	/// What each watch of `kept` that began says of the run so far, also where it ended.
	std::vector<WatchTold> runs(const KeptNames &kept) const;
	/// Ends the watches for the whole run, as the game ends, and gives what each says of it.
	std::vector<RunVerdict> end_runs();

	/// Begins to read figures for one answer. Nothing with the unknown names in `unknown`.
	std::optional<std::int64_t> begin_reading(const std::vector<std::string> &names, std::int64_t last_usec, std::vector<std::string> &unknown);
	struct Read {
		WatchColumn column;
		bool higher_is_worse = true;
		double now = 0.0;
		LiveFigures::Samples samples;
	};
	/// What the reading `number` has, and ends it. Nothing while it still waits for its time, and no lines where it is gone.
	std::optional<std::vector<Read>> end_reading(std::int64_t number);
	/// Why the engine did not draw for all the time of the newest values.
	std::optional<Undrawn> undrawn() const { return figures_.undrawn(); }

	/// Forgets everything of an agent whose last connection closed.
	void forget(const std::string &client);
	/// Ends everything, as the link closes.
	void clear();

	// What the panel shows.
	std::vector<std::string> held_lines() override;
	std::size_t held_count() const override;
	void end_all() override;

	LogMatches &log() { return log_; }

private:
	struct Board {
		WatchLimits limits;
		WatchEvents events;
		/// The oldest first, those that ended too.
		std::vector<std::unique_ptr<LiveWatch>> watches;

		std::size_t running() const;
		/// What the rings of its watches take.
		std::size_t ring_bytes() const;
	};
	/// A reading that nobody fetches ends by itself.
	struct Reading {
		std::int64_t number = 0;
		std::vector<std::uint32_t> slots;
		std::int64_t last_usec = 0;
		std::int64_t ready_usec = 0;
	};

	static void on_shared_frame();
	void on_frame();
	/// Is called once in each frame while it has work, and not at all without.
	void update_hold();
	Board &board_of(const std::string &client);
	/// The memory that the other agents may use.
	std::int64_t memory_of_others(const std::string &client) const;
	static void share_memory(Board &board);
	void finish(Board &board, LiveWatch &watch, WatchEnd end, std::int64_t now_usec);
	void let_go(const std::vector<std::uint32_t> &slots);
	void hand_out_log(std::int64_t now_usec);
	/// The person marked a moment.
	void on_press(const PersonMarks::Press &press);
	void hand_out_pictures();
	void set_picture(const MarkPictures::Target &target, const EventPicture &picture);
	/// Calls `work` with each watch that runs, and its board.
	template <typename Work>
	void for_each_running(Work &&work);
	/// What came from `from_usec` to `to_usec` as far as `watch` records it.
	/// Gives the watches on the budgets the figures that have a budget only now.
	void take_new_budgets();
	MomentTold moment_of(const Board &board, const LiveWatch &watch, std::int64_t from_usec, std::int64_t to_usec) const;
	WatchTold described(const LiveWatch &watch, const Board &board, std::int64_t now_usec) const;

	LiveFigures figures_;
	LongFrameReader long_frames_;
	PersonMarks marks_{ [this](const PersonMarks::Press &press) { on_press(press); } };
	MarkPictures pictures_;
	LogMatches log_;
	/// The messages that came, in room that is used again.
	std::vector<LogMatches::Match> came_;
	std::map<std::string, Board> boards_;
	std::vector<Reading> readings_;
	logic::RateClock rows_{ FRAME_INTERVAL_USEC };
	godot::ObjectID tree_id_;
	bool is_called_ = false;
	std::uint32_t last_watch_ = 0;
	std::int64_t last_reading_ = 0;
};

} // namespace gubbins::remote
