#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/logic/redactor.h"
#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/long_frames.h"
#include "modules/remote/logic/watch_events.h"
#include "modules/remote/logic/watch_texts.h"

namespace gubbins::remote {

/// What the main thread tells of a span of time, as plain values. The messages come from the log ring, on another thread.
struct MomentTold {
	/// The same moment on the clock of the log and on that of the watches.
	std::chrono::steady_clock::time_point now;
	std::int64_t now_usec = 0;
	std::int64_t from_usec = 0;
	std::int64_t to_usec = 0;
	/// The watch that recorded the span.
	WatchTold watch;
	/// All watches of the agent, and the events that they keep.
	std::vector<WatchTold> watches;
	std::vector<WatchEvent> events;
	LongFrameSpan long_frames;
	/// The rows of the watch, where they are asked for and it has some.
	std::shared_ptr<const WatchRecord> record;
};

/// What happened in the game around one moment: its messages, its long frames and the events of watches, in one list by
/// time. The times are those of the watches, in microseconds.
class Moment {
public:
	/// The most messages and long frames that it names. `logs` has the other messages.
	static constexpr std::size_t MOST_MESSAGES = 40;
	static constexpr std::size_t MOST_LONG_FRAMES = 16;

	/// `zero` names the time from which the list counts: "now".
	Moment(std::int64_t zero_usec, std::string zero) : zero_usec_(zero_usec), zero_(std::move(zero)) {}

	/// Adds the messages of `span`, which is that of `told`.
	void add_messages(const LogSpan &span, const MomentTold &told);
	/// Adds the long frames and events of `told`, and what its watch cannot know. After the messages, because an event of the
	/// log has no text of its own where its message is in the list.
	void add_told(const MomentTold &told);

	logic::TextEntries text() const;

private:
	struct Line {
		std::int64_t at_usec = 0;
		/// What it is, in our words.
		std::string what;
		/// What comes from the game. It can be empty.
		std::string text;
		bool is_cut = false;
	};

	void add(std::int64_t at_usec, std::string what, std::string text = {}, bool is_cut = false);
	void add_event(const WatchEvent &event, const WatchTold &watch, const MomentTold &told);
	/// What came before the span and after it, `count` times in all. Nobody kept the times between.
	void add_unsure(std::string what, std::int64_t count, std::int64_t first_usec, std::int64_t last_usec, std::string text, bool is_cut);
	void add_gaps(const MomentTold &told);
	/// Whether the message that made `event` is in the list.
	bool has_message(const WatchEvent &event) const;

	std::int64_t zero_usec_;
	std::string zero_;
	std::vector<Line> lines_;
	/// The first lines, which are messages.
	std::size_t messages_ = 0;
	/// What came perhaps in the span, or only before and after it.
	std::vector<Line> unsure_;
	/// What the list does not have, each a sentence on its own line.
	std::string gaps_;
};

/// The list of `told` with the messages of `ring`.
logic::TextEntries moment_text(const MomentTold &told, const LogRing &ring, std::int64_t zero_usec, std::string zero);
/// The rows and the list of the time before now.
logic::TextEntries before_text(const MomentTold &told, const LogRing &ring);

} // namespace gubbins::remote
