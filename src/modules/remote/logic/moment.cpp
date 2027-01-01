#include "modules/remote/logic/moment.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

#include "modules/remote/logic/node_text.h"

namespace gubbins::remote {

namespace {

std::string seconds_from(std::int64_t zero_usec, std::int64_t at_usec) {
	std::array<char, 48> text{};
	std::snprintf(text.data(), text.size(), "%.2f", static_cast<double>(at_usec - zero_usec) / 1e6);
	return text.data();
}

} // namespace

void Moment::add_messages(const LogSpan &span, std::chrono::steady_clock::time_point now, std::int64_t now_usec) {
	for (const LogEntry &entry : span.entries) {
		const std::int64_t ago = std::chrono::duration_cast<std::chrono::microseconds>(now - entry.came_last).count();
		std::string what = std::string(log_kind_name(entry.kind)) + " #" + std::to_string(entry.last);
		if (entry.count() > 1) {
			const std::int64_t first_ago = std::chrono::duration_cast<std::chrono::microseconds>(now - entry.came_first).count();
			what += ", " + std::to_string(entry.count()) + " times since " + seconds_from(zero_usec_, now_usec - first_ago);
		}
		const std::string_view start = start_of(entry.text, READ_CHARACTERS);
		add(now_usec - ago, std::move(what), std::string(start), start.size() < entry.text.size() || entry.whole_text > 0);
	}
	left_out_ += span.left_out;
	has_lost_ = has_lost_ || span.has_lost;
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
	if (left_out_ > 0) {
		text.add("\n" + std::to_string(left_out_) + " more messages are not shown: errors come first, then warnings, then the newest output. `logs` has them.");
	}
	if (has_lost_) {
		text.add("\nOlder messages of this time are gone, because the game keeps only its last ones.");
	}
	if (!has_long_frames_) {
		text.add("\nLong frames were not recorded. Begin the watch with `long_frames` true.");
	}
	return text;
}

} // namespace gubbins::remote
