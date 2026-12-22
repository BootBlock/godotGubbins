#include "modules/capture/logic/hitch_log.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gubbins::capture {

namespace {

constexpr double USEC_PER_SECOND = 1'000'000.0;

/// The pre-roll's room for spans, each half's and a staged frame's: half of what a hitch keeps.
std::size_t pre_roll_spans(const HitchSettings &settings) {
	return std::max<std::size_t>(settings.max_spans / 2, 1);
}

/// The frames a hitch's record has room for: its pre-roll, its run and its post-roll.
std::size_t hitch_frames(const HitchSettings &settings) {
	return settings.pre_roll + HitchLog::MAX_RUN_FRAMES + settings.post_roll;
}

HitchSettings sanitised(HitchSettings settings) {
	settings.post_roll = std::max<std::size_t>(settings.post_roll, 1);
	settings.keep = std::max<std::size_t>(settings.keep, 1);
	settings.max_spans = std::max<std::size_t>(settings.max_spans, 2);
	return settings;
}

/// Copies the frame at `index` of `from`, with its spans, into `to`.
void copy_frame(const CaptureRecord &from, std::size_t index, CaptureRecord &to) {
	const CapturedFrame &frame = from.frames()[index];
	for (const CapturedSpan &kept : from.spans_of(frame)) {
		to.add_span(kept.span, kept.thread);
	}
	to.add_frame(frame.parts, frame.marks, from.counters_of(index));
}

} // namespace

HitchPart largest_part(const logic::FrameParts &frame) {
	HitchPart largest = HitchPart::WAIT;
	double most = frame.frame_ms - frame.work_ms;
	for (const auto &[part, ms] : { std::pair{ HitchPart::PHYSICS, frame.physics_ms },
				 std::pair{ HitchPart::PROCESS, frame.process_ms }, std::pair{ HitchPart::DRAW, frame.draw_ms } }) {
		if (ms > most) {
			most = ms;
			largest = part;
		}
	}
	return largest;
}

const char *hitch_part_name(HitchPart part) {
	switch (part) {
		case HitchPart::PHYSICS:
			return "physics";
		case HitchPart::PROCESS:
			return "process";
		case HitchPart::DRAW:
			return "draw";
		case HitchPart::WAIT:
			break;
	}
	return "wait";
}

std::vector<CounterChange> counter_changes(const Hitch &hitch, std::span<const std::size_t> order) {
	std::vector<CounterChange> changes;
	const CaptureRecord &record = *hitch.record;
	const std::size_t counters = record.counter_count();
	const std::size_t last = hitch.summary.first + hitch.summary.run_frames - 1;
	if (hitch.summary.run_frames == 0 || last >= record.frames().size()) {
		return changes;
	}
	const std::span<const double> before = record.counters_of(hitch.summary.first > 0 ? hitch.summary.first - 1 : 0);
	const std::span<const double> after = record.counters_of(last);
	const auto add = [&](std::size_t counter) {
		const bool listed = std::any_of(changes.begin(), changes.end(),
				[counter](const CounterChange &change) { return change.counter == counter; });
		if (counter < counters && !listed && std::isfinite(before[counter]) && std::isfinite(after[counter]) &&
				before[counter] != after[counter]) {
			changes.push_back(CounterChange{ counter, before[counter], after[counter] });
		}
	};
	for (const std::size_t counter : order) {
		add(counter);
	}
	for (std::size_t counter = 0; counter < counters; ++counter) {
		add(counter);
	}
	return changes;
}

HitchLog::HitchLog(const HitchSettings &settings) :
		settings_(sanitised(settings)),
		detector_(settings_.thresholds),
		pre_roll_{ CaptureRecord(settings_.pre_roll + 1, pre_roll_spans(settings_), settings_.counters),
			CaptureRecord(settings_.pre_roll + 1, pre_roll_spans(settings_), settings_.counters) } {
	staged_.reserve(pre_roll_spans(settings_));
	slots_.resize(settings_.keep);
	spares_.reserve(std::min(OPENS_BETWEEN_PREPARATIONS, settings_.keep));
	for (Hitch &slot : slots_) {
		slot.record = make_record();
	}
}

std::shared_ptr<CaptureRecord> HitchLog::make_record() const {
	return std::make_shared<CaptureRecord>(hitch_frames(settings_), settings_.max_spans, settings_.counters);
}

void HitchLog::add_span(const ScopeSpan &span, std::uint8_t thread) {
	if (staged_.size() < pre_roll_spans(settings_)) {
		staged_.push_back(CapturedSpan{ span, thread });
	} else {
		++staged_dropped_;
	}
	if (state_ != State::WATCHING && !open_hitch().record->add_span(span, thread)) {
		++open_hitch().summary.dropped_spans;
	}
}

std::uint32_t HitchLog::keep_pre_roll(
		const logic::FrameParts &parts, const logic::FrameMarks &marks, std::span<const double> counters) {
	CaptureRecord *half = &pre_roll_[current_];
	if (half->ended() != CaptureEnd::RECORDING || half->max_spans() - half->spans().size() < staged_.size()) {
		// This half is full: it becomes the older, and the other, emptied, takes the frames from here.
		current_ = 1 - current_;
		half = &pre_roll_[current_];
		half->restart();
	}
	for (const CapturedSpan &kept : staged_) {
		half->add_span(kept.span, kept.thread);
	}
	half->add_frame(parts, marks, counters);
	const std::uint32_t dropped = staged_dropped_;
	staged_.clear();
	staged_dropped_ = 0;
	return dropped;
}

HitchLog::Closed HitchLog::add_frame(const logic::FrameParts &parts, const logic::FrameMarks &marks,
		std::span<const double> counters, const ScopeTotals &totals, std::int64_t frame_number, bool judged) {
	const std::uint32_t dropped = keep_pre_roll(parts, marks, counters);
	Closed closed;
	bool kept_in_open = false;
	if (state_ != State::WATCHING) {
		CaptureRecord &record = *open_hitch().record;
		const std::size_t frames = record.frames().size();
		record.add_frame(parts, marks, counters);
		kept_in_open = record.frames().size() > frames;
		if (!kept_in_open) {
			// The frame's spans did not fit: the hitch is recorded with the frames before it.
			record_open();
			closed.recorded = true;
		}
	}
	const bool hitch = judged && detector_.judge(parts);
	if (kept_in_open) {
		HitchSummary &summary = open_hitch().summary;
		if (state_ == State::RUN && hitch) {
			++summary.run_frames;
			if (parts.frame_ms > open_hitch().record->frames()[summary.peak].parts.frame_ms) {
				take_peak(totals, frame_number);
			}
		} else {
			// The first frame that is not a hitch starts the post-roll; a hitch frame in it is its last, and opens the
			// next hitch below.
			state_ = State::POST_ROLL;
			summary.post_roll_frames = static_cast<std::uint32_t>(++post_roll_);
		}
		if (open_hitch().record->ended() != CaptureEnd::RECORDING || post_roll_ == settings_.post_roll ||
				(state_ == State::POST_ROLL && hitch)) {
			record_open();
			closed.recorded = true;
		}
	}
	if (hitch && state_ == State::WATCHING) {
		open(totals, frame_number, dropped);
		closed.opened = true;
	}
	return closed;
}

void HitchLog::open(const ScopeTotals &totals, std::int64_t frame_number, std::uint32_t dropped) {
	Hitch &slot = slots_[next_];
	if (count_ == slots_.size()) {
		// The oldest hitch kept is the one replaced.
		--count_;
	}
	if (slot.record.use_count() == 1) {
		slot.record->restart();
	} else if (!spares_.empty()) {
		// A holder keeps the slot's record: it takes the spare made for it off the frame.
		slot.record = std::move(spares_.back());
		spares_.pop_back();
		slot.record->restart();
	} else {
		slot.record = make_record();
	}
	slot.summary = HitchSummary{};

	// The pre-roll: the newest frames before this one, back to `pre_roll` of them while their spans fit half the
	// record's room, from the older half and then the newer. This frame is the newer half's last.
	const CaptureRecord &newer = pre_roll_[current_];
	const CaptureRecord &older = pre_roll_[1 - current_];
	const std::size_t room = pre_roll_spans(settings_);
	std::size_t from_newer = newer.frames().size();
	std::size_t from_older = 0;
	std::size_t spans = 0;
	const auto take = [&](const CaptureRecord &half, std::size_t index) {
		const std::size_t frame_spans = half.frames()[index].span_count;
		if (from_newer + from_older > settings_.pre_roll || spans + frame_spans > room) {
			return false;
		}
		spans += frame_spans;
		return true;
	};
	// Every frame of the newer half fits (it holds at most `pre_roll + 1` frames and `room` spans); the older half's
	// newest frames fill what is left.
	for (const CapturedFrame &frame : newer.frames()) {
		spans += frame.span_count;
	}
	for (std::size_t index = older.frames().size(); index > 0 && take(older, index - 1); --index) {
		++from_older;
	}
	CaptureRecord &record = *slot.record;
	for (std::size_t index = older.frames().size() - from_older; index < older.frames().size(); ++index) {
		copy_frame(older, index, record);
	}
	for (std::size_t index = 0; index < from_newer; ++index) {
		copy_frame(newer, index, record);
	}

	HitchSummary &summary = slot.summary;
	summary.serial = ++serial_;
	summary.first = static_cast<std::uint32_t>(record.frames().size() - 1);
	summary.first_frame_number = frame_number;
	summary.run_frames = 1;
	summary.median_frame_ms = detector_.judged_frame_ms();
	summary.median_work_ms = detector_.judged_work_ms();
	summary.dropped_spans = dropped;
	take_peak(totals, frame_number);
	state_ = State::RUN;
	post_roll_ = 0;
}

void HitchLog::take_peak(const ScopeTotals &totals, std::int64_t frame_number) {
	HitchSummary &summary = open_hitch().summary;
	summary.peak = static_cast<std::uint32_t>(open_hitch().record->frames().size() - 1);
	summary.frame_number = frame_number;
	// The costliest scopes, kept in order as each is looked at: a few names a frame, never sorted whole.
	summary.top_scope_count = 0;
	for (const ScopeId id : totals.touched()) {
		const HitchScope scope{ id, totals.ms(id), totals.calls(id) };
		std::size_t at = summary.top_scope_count;
		while (at > 0 && summary.top_scopes[at - 1].ms < scope.ms) {
			--at;
		}
		if (at == HitchSummary::TOP_SCOPES) {
			continue;
		}
		const std::size_t last = std::min(summary.top_scope_count, HitchSummary::TOP_SCOPES - 1);
		for (std::size_t index = last; index > at; --index) {
			summary.top_scopes[index] = summary.top_scopes[index - 1];
		}
		summary.top_scopes[at] = scope;
		summary.top_scope_count = std::min(summary.top_scope_count + 1, HitchSummary::TOP_SCOPES);
	}
}

void HitchLog::record_open() {
	Hitch &hitch = open_hitch();
	hitch.record->end(CaptureEnd::ASKED);
	const CapturedFrame &peak = hitch.record->frames()[hitch.summary.peak];
	recent_.push(static_cast<float>(static_cast<double>(peak.marks.start_usec) / USEC_PER_SECOND));
	next_ = (next_ + 1) % slots_.size();
	count_ = std::min(count_ + 1, slots_.size());
	state_ = State::WATCHING;
	post_roll_ = 0;
}

bool HitchLog::restart() {
	const bool recorded = state_ != State::WATCHING;
	if (recorded) {
		open_hitch().summary.post_roll_frames = static_cast<std::uint32_t>(post_roll_);
		record_open();
	}
	for (CaptureRecord &half : pre_roll_) {
		half.restart();
	}
	current_ = 0;
	staged_.clear();
	staged_dropped_ = 0;
	detector_.restart();
	return recorded;
}

void HitchLog::clear() {
	count_ = 0;
	recent_.clear();
}

void HitchLog::prepare_spares() {
	// Only the slots a hitch can open in before the next call: `open` takes `slots_[next_]`, then the slots after it.
	std::size_t held = 0;
	for (std::size_t ahead = 0; ahead < std::min(OPENS_BETWEEN_PREPARATIONS, slots_.size()); ++ahead) {
		held += slots_[(next_ + ahead) % slots_.size()].record.use_count() > 1 ? 1 : 0;
	}
	while (spares_.size() < held) {
		spares_.push_back(make_record());
	}
	spares_.resize(std::min(spares_.size(), held));
}

const Hitch &HitchLog::at(std::size_t index) const {
	return slots_[(next_ + slots_.size() - count_ + index) % slots_.size()];
}

std::size_t HitchLog::recorded_since(std::int64_t usec) const {
	const auto since = static_cast<float>(static_cast<double>(usec) / USEC_PER_SECOND);
	std::size_t recorded = 0;
	for (std::size_t index = 0; index < recent_.count(); ++index) {
		recorded += recent_.at(index) >= since ? 1 : 0;
	}
	return recorded;
}

} // namespace gubbins::capture
