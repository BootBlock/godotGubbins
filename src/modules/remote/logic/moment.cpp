#include "modules/remote/logic/moment.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>

#include "modules/remote/logic/node_text.h"

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

std::string seconds_from(std::int64_t zero_usec, std::int64_t at_usec) {
	std::array<char, 48> text{};
	std::snprintf(text.data(), text.size(), "%.2f", static_cast<double>(at_usec - zero_usec) / 1e6);
	return text.data();
}

std::int64_t usec_between(Clock::time_point from, Clock::time_point to) {
	return std::chrono::duration_cast<std::chrono::microseconds>(to - from).count();
}

} // namespace

void Moment::add_told(const MomentTold &told) {
	for (const LongFrame &frame : told.long_frames.frames) {
		add(frame.at_usec, "long frame " + number_text(frame.peak_ms, logic::ValueUnit::MILLISECONDS, 1), frame.text);
	}
	for (const WatchEvent &event : told.events) {
		const auto watch = std::find_if(told.watches.begin(), told.watches.end(), [&event](const WatchTold &one) { return one.id == event.watch; });
		if (watch != told.watches.end()) {
			add_event(event, *watch, told);
		}
	}
	if (told.long_frames.left_out > 0) {
		gaps_ += "\n" + std::to_string(told.long_frames.left_out) + " shorter long frames are not shown.";
	}
	if (told.long_frames.has_lost) {
		gaps_ += "\nOlder long frames of this time are gone, because the memory was full.";
	}
	if (!told.watch.records_long_frames) {
		gaps_ += "\nLong frames were not recorded. Begin the watch with `long_frames` true.";
	} else if (told.watch.began_usec > told.from_usec) {
		gaps_ += "\nLong frames are known only from " + seconds_from(zero_usec_, told.watch.began_usec) + " s, when the watch " + told.watch.name + " began.";
	}
}

void Moment::add_event(const WatchEvent &event, const WatchTold &watch, const MomentTold &told) {
	const std::string name = "event #" + std::to_string(event.number) + " of " + watch.name;
	// The list has the message, or the long frame, itself.
	const bool is_listed = watch.on == WatchOn::LOG || (watch.on == WatchOn::LONG_FRAME && told.watch.records_long_frames);
	const auto is_inside = [&told](std::int64_t usec) { return usec >= told.from_usec && usec <= told.to_usec; };
	if (is_inside(event.began_usec)) {
		const bool has_worst = watch.on == WatchOn::FIGURE || (!is_listed && !std::isnan(event.worst));
		add(event.began_usec, name + (watch.on == WatchOn::FIGURE ? " began" : "") + (has_worst ? ", worst " + worst_text(watch, event.worst) : std::string()), is_listed ? std::string() : event.text, event.is_cut);
	}
	if (event.ended_usec > event.began_usec && is_inside(event.ended_usec)) {
		add(event.ended_usec, name + (watch.on == WatchOn::FIGURE ? " ended" : " came again, " + std::to_string(event.count) + " times in all"));
	}
}

void Moment::add_messages(const LogSpan &span, Clock::time_point now, std::int64_t now_usec) {
	for (const LogEntry &entry : span.entries) {
		std::string what = std::string(log_kind_name(entry.kind)) + " #" + std::to_string(entry.last);
		if (entry.count() > 1) {
			what += ", " + std::to_string(entry.count()) + " times since " + seconds_from(zero_usec_, now_usec - usec_between(entry.came_first, now));
		}
		const std::string_view start = start_of(entry.text, READ_CHARACTERS);
		add(now_usec - usec_between(entry.came_last, now), std::move(what), std::string(start), start.size() < entry.text.size() || entry.whole_text > 0);
	}
	if (span.left_out > 0) {
		gaps_ += "\n" + std::to_string(span.left_out) + " more messages are not shown: errors come first, then warnings, then the newest output. `logs` has them.";
	}
	if (span.lost > 0) {
		gaps_ += "\nAbout " + std::to_string(span.lost) + (span.lost == 1 ? " older message" : " older messages") + " of this time went, because the game keeps only its last ones.";
	}
}

void Moment::add(std::int64_t at_usec, std::string what, std::string text, bool is_cut) {
	lines_.push_back({ at_usec, std::move(what), std::move(text), is_cut });
}

logic::TextEntries Moment::text() const {
	std::vector<Line> lines = lines_;
	// Those of the same time stay in the order in which they were added.
	std::stable_sort(lines.begin(), lines.end(), [](const Line &one, const Line &other) { return one.at_usec < other.at_usec; });
	logic::TextEntries text;
	text.add(lines.empty() ? "\nNo message, long frame or event is known from this time." : "\nWhat happened. Time from " + zero_ + " in s:");
	for (const Line &line : lines) {
		text.add("\n" + seconds_from(zero_usec_, line.at_usec) + " " + line.what + (line.text.empty() ? std::string() : ": " + marked_string(line.text, line.is_cut)));
	}
	text.add(gaps_);
	return text;
}

logic::TextEntries moment_text(const MomentTold &told, const LogRing &ring, std::int64_t zero_usec, std::string zero) {
	const auto on_log_clock = [&told](std::int64_t usec) { return told.now - std::chrono::microseconds(told.now_usec - usec); };
	Moment moment(zero_usec, std::move(zero));
	moment.add_messages(ring.between(on_log_clock(told.from_usec), on_log_clock(told.to_usec), Moment::MOST_MESSAGES), told.now, told.now_usec);
	moment.add_told(told);
	return moment.text();
}

logic::TextEntries before_text(const MomentTold &told, const LogRing &ring) {
	const std::string zero = "now";
	logic::TextEntries text;
	if (told.record != nullptr && !told.record->times_usec.empty()) {
		add_rows(text, *told.record, told.watch.columns, told.now_usec, zero);
	} else {
		text.add(told.watch.columns.empty() ? "\nThe watch has no figures. Begin it with `names` to record some." : "\nThe watch has no rows yet.");
	}
	text.add(moment_text(told, ring, told.now_usec, zero));
	return text;
}

} // namespace gubbins::remote
