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
	add_gaps(told);
}

void Moment::add_gaps(const MomentTold &told) {
	if (told.long_frames.left_out > 0) {
		gaps_ += "\n" + std::to_string(told.long_frames.left_out) + " shorter long frames are not shown.";
	}
	if (told.long_frames.has_lost) {
		gaps_ += "\nOlder long frames of this time may be gone, because the game keeps only its last " + std::to_string(LongFrames::MOST_KEPT) + ".";
	}
	const std::int64_t since = told.watch.long_frames_since_usec;
	if (!told.watch.records_long_frames) {
		gaps_ += "\nLong frames were not recorded. Begin the watch with `long_frames` true.";
	} else if (since == 0 || since > told.to_usec) {
		gaps_ += "\nLong frames are not known for this time. After the watch begins, the recorder can need about 120 frames.";
	} else if (since > told.from_usec) {
		gaps_ += "\nLong frames are known only from " + seconds_from(zero_usec_, since) + ", after the watch " + told.watch.name + " began.";
	}
	const bool is_known = told.watch.records_long_frames && since != 0 && since <= told.to_usec;
	if (is_known && told.watch.ended_usec != 0 && told.watch.ended_usec < told.to_usec) {
		gaps_ += "\nLong frames are known only until " + seconds_from(zero_usec_, told.watch.ended_usec) + ", when the watch " + told.watch.name + " ended.";
	}
	for (const WatchTold &watch : told.watches) {
		const bool ran = watch.began_usec <= told.to_usec && (watch.ended_usec == 0 || watch.ended_usec >= told.from_usec);
		if (const std::int64_t missing = watch.tally.held_back + watch.tally.dropped; ran && missing > 0) {
			gaps_ += "\nThe watch " + watch.name + " did not keep " + std::to_string(missing) + " of its events, so some can be missing here. Use `events` for the reason.";
		}
	}
}

bool Moment::has_message(const WatchEvent &event) const {
	const auto last = lines_.begin() + static_cast<std::ptrdiff_t>(messages_);
	return std::any_of(lines_.begin(), last, [&event](const Line &line) {
		// A text that was cut can end earlier here than there.
		return line.text == event.text || (line.is_cut && event.text.starts_with(line.text)) || (event.is_cut && line.text.starts_with(event.text));
	});
}

void Moment::add_unsure(std::string what, std::int64_t count, std::int64_t first_usec, std::int64_t last_usec, std::string text, bool is_cut) {
	// Of two, each time is known, and none is in the span.
	if (count > 2) {
		unsure_.push_back({ first_usec, std::move(what) + ", " + std::to_string(count) + " times from " + seconds_from(zero_usec_, first_usec) + " to " + seconds_from(zero_usec_, last_usec), std::move(text), is_cut });
	}
}

void Moment::add_event(const WatchEvent &event, const WatchTold &watch, const MomentTold &told) {
	const bool is_condition = watch.on == WatchOn::FIGURE || event.broken.has_value();
	const bool is_open = event.ended_usec == WatchEvent::STILL_OPEN;
	// A condition that is still true ends with its watch.
	const bool goes_on = is_open && watch.ended_usec == 0;
	const std::int64_t ended = is_open ? watch.ended_usec : event.ended_usec;
	if (event.began_usec > told.to_usec || (!goes_on && ended < told.from_usec)) {
		return;
	}
	const std::string name = "event #" + std::to_string(event.number) + " of " + watch.name;
	const std::string worst = is_condition || !std::isnan(event.worst) ? ", worst " + worst_text(watch, event) : std::string();
	const std::string text = watch.on == WatchOn::LOG && has_message(event) ? std::string() : event.text;
	const bool has_begin = event.began_usec >= told.from_usec;
	const bool has_end = !goes_on && ended <= told.to_usec;
	if (has_begin) {
		add(event.began_usec, name + (is_condition ? " began" : "") + worst, text, event.is_cut);
	} else if (is_condition) {
		add(told.from_usec, name + " is true since " + seconds_from(zero_usec_, event.began_usec) + worst);
	} else if (!has_end) {
		add_unsure(name, event.count, event.began_usec, ended, text, event.is_cut);
	}
	if (!has_end || ended == event.began_usec) {
		return;
	}
	if (is_condition) {
		add(ended, name + (is_open ? " was still true as the watch ended" : event.is_lost ? " ended, because its figure was no longer measured" : " ended"));
	} else {
		add(ended, name + " came again, " + std::to_string(event.count) + " times in all", has_begin ? std::string() : text, event.is_cut);
	}
}

void Moment::add_messages(const LogSpan &span, const MomentTold &told) {
	const auto on_watch_clock = [&told](Clock::time_point time) { return told.now_usec - std::chrono::duration_cast<std::chrono::microseconds>(told.now - time).count(); };
	for (const LogEntry &entry : span.entries) {
		const std::int64_t first = on_watch_clock(entry.came_first);
		const std::int64_t last = on_watch_clock(entry.came_last);
		const std::string_view start = start_of(entry.text, READ_CHARACTERS);
		const bool is_cut = start.size() < entry.text.size() || entry.whole_text > 0;
		const bool goes_on = last > told.to_usec;
		if (goes_on && first < told.from_usec) {
			add_unsure(std::string(log_kind_name(entry.kind)) + " #" + std::to_string(entry.first), entry.count(), first, last, std::string(start), is_cut);
			continue;
		}
		std::string what = std::string(log_kind_name(entry.kind)) + " #" + std::to_string(goes_on ? entry.first : entry.last);
		if (entry.count() > 1) {
			what += ", " + std::to_string(entry.count()) + " times " + (goes_on ? "from " : "since ") + seconds_from(zero_usec_, first) + (goes_on ? " to " + seconds_from(zero_usec_, last) : std::string());
		}
		add(goes_on ? first : last, std::move(what), std::string(start), is_cut);
	}
	messages_ = lines_.size();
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
	for (const Line &line : unsure_) {
		text.add("\nPerhaps also in this time, because only the first and the last time are kept: " + line.what + ": " + marked_string(line.text, line.is_cut));
	}
	text.add(gaps_);
	return text;
}

logic::TextEntries moment_text(const MomentTold &told, const LogRing &ring, std::int64_t zero_usec, std::string zero) {
	const auto on_log_clock = [&told](std::int64_t usec) { return told.now - std::chrono::microseconds(told.now_usec - usec); };
	Moment moment(zero_usec, std::move(zero));
	moment.add_messages(ring.between(on_log_clock(told.from_usec), on_log_clock(told.to_usec), Moment::MOST_MESSAGES), told);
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
