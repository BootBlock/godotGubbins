#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/logic/redactor.h"
#include "modules/remote/logic/log_ring.h"

namespace gubbins::remote {

/// What happened in the game around one moment: its messages, its long frames and the events of watches, in one list by
/// time. The times are those of the watches, in microseconds.
class Moment {
public:
	/// The most messages that it names. `logs` has the others.
	static constexpr std::size_t MOST_MESSAGES = 40;

	/// `zero` names the time from which the list counts: "now".
	Moment(std::int64_t zero_usec, std::string zero) : zero_usec_(zero_usec), zero_(std::move(zero)) {}

	/// Adds the messages of `span`. `now` and `now_usec` are the same moment on the clock of the log and on that of the watches.
	void add_messages(const LogSpan &span, std::chrono::steady_clock::time_point now, std::int64_t now_usec);
	/// Adds a long frame or an event. `text` comes from the game, and can be empty.
	void add(std::int64_t at_usec, std::string what, std::string text = {}, bool is_cut = false);
	/// Nobody recorded long frames, so the list cannot tell of one.
	void without_long_frames() { has_long_frames_ = false; }

	logic::TextEntries text() const;

private:
	struct Line {
		std::int64_t at_usec = 0;
		/// What it is, in our words.
		std::string what;
		std::string text;
		bool is_cut = false;
	};

	std::int64_t zero_usec_;
	std::string zero_;
	std::vector<Line> lines_;
	std::int64_t left_out_ = 0;
	bool has_lost_ = false;
	bool has_long_frames_ = true;
};

} // namespace gubbins::remote
