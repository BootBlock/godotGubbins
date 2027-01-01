#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/logic/log_kind.h"
#include "core/logic/redactor.h"

namespace gubbins::remote {

using logic::LogKind;
using logic::log_kind_name;

/// Whether `line` begins the report that the engine writes of a crash.
bool starts_crash(std::string_view line);

/// The first `most` bytes of `text`, or fewer where that would cut a character.
std::string_view start_of(std::string_view text, std::size_t most);

/// A message of the game, or the same one several times in a row.
struct LogEntry {
	/// The numbers of the first and the last time. Each message of a game has a number, from 1.
	std::int64_t first = 0;
	std::int64_t last = 0;
	LogKind kind = LogKind::OUTPUT;
	bool on_main_thread = true;
	std::string text;
	/// The scripts that ran, the innermost first, or empty.
	std::string stack;
	/// The bytes of the whole text and the whole stack where the ring cut them, or 0.
	std::size_t whole_text = 0;
	std::size_t whole_stack = 0;
	/// How many private values the ring took out of a long one.
	std::int64_t redacted = 0;
	/// When the first and the last time came.
	std::chrono::steady_clock::time_point came_first;
	std::chrono::steady_clock::time_point came_last;

	std::int64_t count() const { return last - first + 1; }
	bool is_same(const LogEntry &other) const {
		return kind == other.kind && on_main_thread == other.on_main_thread && text == other.text && stack == other.stack &&
				whole_text == other.whole_text && whole_stack == other.whole_stack;
	}
};

/// Which messages a reader wants.
struct LogFilter {
	bool errors = true; ///< Of any kind.
	bool warnings = true;
	bool output = false;

	bool takes(LogKind kind) const {
		return kind == LogKind::OUTPUT ? output : kind == LogKind::WARNING ? warnings : errors;
	}
};

/// The filter that takes the kinds of `words` ("error", "warning", "output"), the default one for no words, and nothing
/// where a word is no kind.
std::optional<LogFilter> log_filter(const std::vector<std::string_view> &words);

/// What `LogRing::read` found.
struct LogPage {
	std::vector<LogEntry> entries;
	/// The number to ask from next, so nothing comes twice.
	std::int64_t next = 0;
	/// Whether more entries are there after `next`.
	bool has_more = false;
	/// How many messages after the number asked are gone, because the ring was full.
	std::int64_t lost = 0;
	/// How many private values the ring took out of the entries already.
	std::int64_t redacted = 0;
};

/// The messages of a span of time.
struct LogSpan {
	/// In the order in which they came last.
	std::vector<LogEntry> entries;
	/// How many more entries there are, which matter less or are older.
	std::int64_t left_out = 0;
	/// How many messages of the span are gone, because the ring was full. It counts whole seconds, so those that came less
	/// than a second outside of the span can be in it.
	std::int64_t lost = 0;
};

/// The last messages of a game, from any thread, so that they can be read while its main thread stands still.
class LogRing {
public:
	static constexpr std::size_t MOST_ENTRIES = 2'000;
	static constexpr std::size_t MOST_BYTES = std::size_t{ 1 } << 20;
	/// The most of one text or one stack. The rest is cut, and the reader is told.
	static constexpr std::size_t MOST_TEXT = std::size_t{ 16 } << 10;
	/// The seconds for which it knows how many messages went. Past that, each of two joins the next one.
	static constexpr std::size_t MOST_GONE_SECONDS = 1'024;

	/// Takes what is private out of a text, and leaves its last bytes out, as many as the second value says.
	using Clean = std::function<logic::Redaction(std::string_view, std::size_t)>;
	/// What a text passes before it is cut, because nobody knows a private value of which the cut left only a part. Give it
	/// before the first message.
	void clean_before_cut(Clean clean) { clean_ = std::move(clean); }

	/// Keeps a message, with the next number. `first` and `last` need no value.
	void add(LogEntry entry);

	/// The entries after the number `after`, the oldest first, up to about `most_bytes` of text but at least one.
	LogPage read(std::int64_t after, std::size_t most_bytes, const LogFilter &filter) const;

	/// The entries that came from `from` to `to`, at most `most` of them: errors first, then warnings, then output, and of each
	/// kind the newest. One that came before and after that time, and never between the two as far as the ring knows, is among them.
	LogSpan between(std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to, std::size_t most) const;

	/// How many errors of any kind, and how many warnings, came, and the number of the last message.
	struct Counts {
		std::int64_t errors = 0;
		std::int64_t warnings = 0;
		/// The number of the last message of any kind, 0 before the first.
		std::int64_t last = 0;
	};
	Counts counts() const;

	/// How long ago the last message came, or nothing before the first.
	std::optional<std::chrono::milliseconds> silence() const;

	/// Whether the last sign of the main thread is a script error: with a debugger, the game stands still there, while
	/// other threads go on and print.
	bool ends_with_main_script_error() const;
	/// Whether the main thread crashed. The engine then writes a report, which can take seconds, before the game is gone.
	bool main_crashed() const;
	/// The main thread runs, so its last error did not stop it, or no longer does. A game that a debugger lets go on
	/// may print nothing more.
	void main_goes_on();

private:
	void note_gone(const LogEntry &entry);
	/// How many messages went of those that came from `from` to `to`.
	std::int64_t gone_between(std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to) const;
	/// Cuts a text that is too long. Gives how many private values went, and in `whole` how long it was.
	std::int64_t cut(std::string &text, std::size_t &whole) const;

	Clean clean_;
	mutable std::mutex mutex_;
	std::deque<LogEntry> entries_;
	std::size_t bytes_ = 0;
	std::int64_t last_number_ = 0;
	std::chrono::steady_clock::time_point last_came_;
	/// The number of the last message that the ring let go of in each second, the oldest first. Empty while it has all.
	struct Gone {
		std::chrono::seconds second{ 0 };
		std::int64_t last = 0;
	};
	std::vector<Gone> gone_;
	Counts counts_;
	bool main_ends_with_script_error_ = false;
	bool main_crashed_ = false;
};

/// Stands between two messages of a text that has passed the redactor, so its reader can take them apart again. The ring
/// takes its last character out of the messages.
inline constexpr std::string_view LOG_SEPARATOR = "\n\x1e";

/// `entry` as a reader sees it: "#12 script error (3 times): text", then its stack.
std::string log_text(const LogEntry &entry);
/// The messages of `page` as readers see them, with `LOG_SEPARATOR` between them. Each text and each stack is an entry for
/// the redactor.
logic::TextEntries log_entries(const LogPage &page);

} // namespace gubbins::remote
