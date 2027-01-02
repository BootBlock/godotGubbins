#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/figures/live_figures.h"
#include "core/logic/sustain.h"
#include "core/logic/trigger_evaluator.h"
#include "modules/remote/budget_watch.h"
#include "modules/remote/logic/mark_run.h"
#include "modules/remote/logic/watch_episode.h"
#include "modules/remote/logic/watch_events.h"
#include "modules/remote/long_frame_reader.h"
#include "modules/remote/logic/watch_plan.h"
#include "modules/remote/logic/watch_ring.h"
#include "modules/remote/logic/watch_texts.h"
#include "modules/remote/node_value.h"
#include "modules/remote/person_marks.h"

namespace gubbins::remote {

/// One watch as it runs: reads its row of numbers, judges its condition, and gives its events to the board of its agent.
/// A frame allocates nothing, except where an event begins or its record is kept.
class LiveWatch {
public:
	/// What a frame gives each watch.
	struct Frame {
		std::int64_t now_usec = 0;
		/// The newest values of the figures.
		std::span<const double> figures;
		/// Four times a second: there are new values, and a row is kept.
		bool is_row = false;
	};

	/// Nothing with the reason in `problem`, and then it has taken none of `figures`.
	/// The readers must live longer than the watch.
	static std::unique_ptr<LiveWatch> make(std::uint32_t id, WatchPlan plan, LiveFigures &figures, LongFrameReader &long_frames, PersonMarks &marks, std::string &problem);
	~LiveWatch();
	LiveWatch(const LiveWatch &) = delete;
	LiveWatch &operator=(const LiveWatch &) = delete;

	std::uint32_t id() const { return id_; }
	const WatchPlan &plan() const { return plan_; }
	bool runs() const { return end_ == WatchEnd::RUNS; }
	WatchEnd end() const { return end_; }
	bool is_over(std::int64_t now_usec) const { return now_usec >= until_usec_; }
	bool higher_is_worse() const { return higher_is_worse_; }
	const std::vector<WatchColumn> &columns() const { return columns_; }
	/// The slots that it has of the figures, which who ends it lets go.
	std::vector<std::uint32_t> slots() const;
	std::size_t ring_bytes() const { return ring_.has_value() ? WatchRing::bytes_of(columns_.size()) : 0; }

	void on_frame(const Frame &frame, WatchEvents &events);
	/// The time that a frame took of it.
	void add_cost(std::int64_t nsec) {
		cost_nsec_ += nsec;
		++cost_frames_;
	}
	double cost_us() const { return cost_frames_ == 0 ? 0.0 : static_cast<double>(cost_nsec_) / static_cast<double>(cost_frames_) / 1e3; }
	std::int64_t began_usec() const { return began_usec_; }
	/// When it ended, or 0 while it runs.
	std::int64_t ended_usec() const { return runs() ? 0 : until_usec_; }
	bool records_long_frames() const { return records_long_frames_; }
	/// Since when it knows of long frames, or 0 where it does not yet.
	std::int64_t long_frames_since_usec() const { return long_frames_since_usec_; }
	/// Its rows since `from_usec`, or null where it has none.
	std::shared_ptr<const WatchRecord> record(std::int64_t from_usec) const { return ring_.has_value() ? ring_->record(from_usec) : nullptr; }
	double left_s(std::int64_t now_usec) const { return static_cast<double>(until_usec_ - now_usec) / 1e6; }

	/// A message, a finding or a long frame. Gives the number of its event, or 0 where there is no new one.
	std::int64_t note(WatchEvents &events, std::int64_t now_usec, std::string text, bool is_cut, std::int64_t count, double worst);
	/// The key that the person presses for it, or nothing.
	const std::optional<MarkKey> &key() const { return key_; }
	struct Marked {
		bool is_kept = false;
		/// The number of the new event, or 0 where the press belongs to the last one.
		std::int64_t event = 0;
	};
	/// The person pressed its key. One soon after the last belongs to the same event.
	Marked mark(WatchEvents &events, const PersonMarks::Press &press);
	/// Messages that came too quickly to be looked at.
	void note_uncounted(WatchEvents &events, std::int64_t now_usec, std::int64_t count) const {
		if (now_usec >= starts_usec_) {
			events.hold_back(id_, count);
		}
	}
	/// Whether figures got a budget that it has no column for.
	bool wants_figures() const { return budgets_ != nullptr && !budgets_->missing().empty(); }
	/// Takes those figures from `figures`, which are applied after it, as far as they fit in `most_bytes` with their record.
	void take_figures(LiveFigures &figures, std::size_t most_bytes);
	/// Keeps the records that are still to come as they are, and frees its room.
	void finish(WatchEnd end, std::int64_t now_usec, WatchEvents &events);
	bool has_end_news() const { return is_end_new_; }
	/// Whether its time was over and no answer told it yet. Once true.
	bool take_end_news() { return std::exchange(is_end_new_, false); }
	/// What the run says of the budgets, for a watch on them.
	std::optional<BudgetsTold> budgets() const { return budgets_ != nullptr ? budgets_->told() : last_budgets_; }
	std::vector<WatchTold::Gone> gone(std::int64_t now_usec) const;
	const WatchTold::Unknown &unknown() const { return unknown_; }
	/// The last `WatchEvent::change` that an answer told.
	std::int64_t told() const { return told_; }
	void set_told(std::int64_t number) { told_ = number; }

private:
	/// A node's number, and since when there is no node.
	struct NodeNumber {
		std::size_t column = 0;
		NodeValue value;
		std::int64_t gone_usec = 0;
	};

	LiveWatch(std::uint32_t id, WatchPlan plan, LongFrameReader &long_frames, PersonMarks &marks) : id_(id), plan_(std::move(plan)), long_frames_(long_frames), marks_(marks) {}

	void let_go();
	void read_figures(const Frame &frame);
	void read_nodes(const Frame &frame);
	/// Keeps whether the condition had an answer for the last `since_usec`.
	void note_answer(bool is_known, std::int64_t since_usec);
	void judge(const Frame &frame, WatchEvents &events);
	void look_at_findings(std::int64_t now_usec, WatchEvents &events);
	void look_at_long_frames(std::int64_t now_usec, WatchEvents &events);
	void expect_record(std::int64_t number, std::int64_t now_usec);
	void expect_records(const BudgetWatch::Begun &begun);
	/// Judges a row of the budgets that still waits, before its values go.
	void judge_last_row(WatchEvents &events);
	/// Keeps the record of each event whose time for it is not after `until_usec`.
	void keep_records(std::int64_t until_usec, WatchEvents &events);

	const std::uint32_t id_;
	const WatchPlan plan_;
	LongFrameReader &long_frames_;
	PersonMarks &marks_;
	std::vector<WatchColumn> columns_;
	/// For each column its slot among the figures, or nothing for a value of a node.
	std::vector<std::optional<std::uint32_t>> slots_;
	std::vector<NodeNumber> nodes_;
	/// For a watch with a condition: what each of `slots_` needs, and why some say nothing now.
	std::vector<FigureNeed> needs_;
	bool needs_renderer_ = false;
	bool needs_picture_ = false;
	NoPicture no_picture_;
	WatchTold::Unknown unknown_;
	std::vector<double> row_;
	std::optional<WatchRing> ring_;
	trigger::ProgramState state_;
	trigger::Sustain sustain_;
	bool higher_is_worse_ = true;

	std::int64_t long_frames_since_usec_ = 0;
	std::int64_t began_usec_ = 0;
	/// When its events begin to count.
	std::int64_t starts_usec_ = 0;
	/// Whether `budgets_` still has a row to judge. It is here because most frames need nothing else of `budgets_`, which is not in
	/// the cache then.
	bool row_waits_ = false;
	std::int64_t until_usec_ = 0;
	std::int64_t judged_usec_ = 0;
	WatchEpisode episode_;
	/// For a watch on the budgets, and what it said as it ended.
	std::unique_ptr<BudgetWatch> budgets_;
	std::optional<BudgetsTold> last_budgets_;
	/// The events without their record, the oldest first, and when each gets it.
	struct Expected {
		std::int64_t number = 0;
		std::int64_t usec = 0;
	};
	std::vector<Expected> expects_;
	/// The number of the last finding, or of the last long frame, that it looked at.
	std::int64_t seen_ = 0;
	bool records_long_frames_ = false;
	bool holds_long_frames_ = false;
	std::optional<MarkKey> key_;
	bool holds_key_ = false;
	MarkRun mark_run_;
	bool holds_findings_ = false;

	WatchEnd end_ = WatchEnd::RUNS;
	bool is_end_new_ = false;
	std::int64_t told_ = 0;
	std::int64_t cost_nsec_ = 0;
	std::int64_t cost_frames_ = 0;
};

} // namespace gubbins::remote
