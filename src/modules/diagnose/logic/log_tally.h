#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::diagnose {

/// A place in the scripts that prints, and how many of the messages counted are estimated to be its own.
struct LogPlace {
	/// "res://enemy.gd:41", or empty for the messages that no script printed or whose place was not read.
	std::string where;
	double messages = 0.0;
};

/// Counts the messages that a game prints, from any thread, and estimates which places print them.
///
/// To read which script prints costs far more than to count, so only a sample is read. In each span of time every message
/// has the same chance to be the one whose place stands for them all: the first is taken, the second replaces it with a
/// chance of a half, the third of a third. A sample at fixed times would always meet the first of the messages that one
/// frame prints, and never the others. A span of a thousand messages reads some eight places.
///
/// The places are those of the last one or two windows, so what a game printed long ago does not hide what it prints now.
class LogTally {
public:
	/// The span that one place stands for, the window that places are kept for, and the most places kept apart; the messages of any other have no place.
	static constexpr std::int64_t SPAN_USEC = 100'000;
	static constexpr std::int64_t WINDOW_USEC = 10'000'000;
	static constexpr std::size_t MOST_PLACES = 256;
	/// What `add` gives for a message whose place is not needed.
	static constexpr std::uint64_t NOT_CHOSEN = 0;

	explicit LogTally(std::int64_t window_usec = WINDOW_USEC) : window_usec_(window_usec) {}

	/// Counts a message printed at `now_usec`. Where it is chosen, the caller reads its place and gives it to `place`
	/// with the number this returns.
	std::uint64_t add(std::int64_t now_usec);
	/// The place of the message that `add` chose as `chosen`. One that a later message replaced meanwhile is left out.
	void place(std::uint64_t chosen, std::string_view where);

	/// The messages counted since the last `clear`.
	std::int64_t messages() const;
	/// The places that print the most, the span under way included: at most `most`, the greatest first.
	std::vector<LogPlace> places(std::size_t most) const;
	/// Forgets everything.
	void clear();

private:
	using Places = std::map<std::string, double, std::less<>>;

	static void give(Places &places, const std::string &where, double messages);
	/// Ends the span under way, and the window where it is over.
	void end_span(std::int64_t now_usec);
	/// A number from 0 up to `below`.
	std::uint64_t random(std::uint64_t below);

	mutable std::mutex mutex_;
	const std::int64_t window_usec_;
	/// The places of the window under way, and of the one before it.
	Places places_;
	Places before_;
	std::int64_t window_start_ = 0;
	std::int64_t messages_ = 0;
	/// The span under way: its start, its messages, and the last one chosen with its place.
	std::int64_t span_start_ = 0;
	std::int64_t in_span_ = 0;
	std::uint64_t chosen_ = NOT_CHOSEN;
	std::string where_;
	std::uint64_t random_ = 0x9E3779B97F4A7C15U;
};

} // namespace gubbins::diagnose
