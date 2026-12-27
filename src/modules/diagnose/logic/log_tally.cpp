#include "modules/diagnose/logic/log_tally.h"

#include <algorithm>
#include <utility>

namespace gubbins::diagnose {

std::uint64_t LogTally::random(std::uint64_t below) {
	random_ ^= random_ << 13U;
	random_ ^= random_ >> 7U;
	random_ ^= random_ << 17U;
	return random_ % below;
}

void LogTally::give(Places &places, const std::string &where, double messages) {
	if (messages <= 0.0) {
		return;
	}
	const auto known = places.find(where);
	if (known != places.end()) {
		known->second += messages;
	} else {
		places[places.size() < MOST_PLACES ? where : std::string()] += messages;
	}
}

void LogTally::end_span(std::int64_t now_usec) {
	give(places_, where_, static_cast<double>(in_span_));
	where_.clear();
	in_span_ = 0;
	span_start_ = now_usec;
	const std::int64_t past = now_usec - window_start_;
	if (past < window_usec_) {
		return;
	}
	// A window with no message in it leaves none before this one.
	before_ = past < 2 * window_usec_ ? std::move(places_) : Places();
	places_.clear();
	window_start_ = now_usec;
}

std::uint64_t LogTally::add(std::int64_t now_usec) {
	const std::lock_guard<std::mutex> lock(mutex_);
	if (in_span_ == 0 || now_usec - span_start_ >= SPAN_USEC) {
		end_span(now_usec);
	}
	++messages_;
	++in_span_;
	if (random(static_cast<std::uint64_t>(in_span_)) != 0) {
		return NOT_CHOSEN;
	}
	// Until its place is given, the span has none: the place of the message it replaces is not its own.
	where_.clear();
	return ++chosen_;
}

void LogTally::place(std::uint64_t chosen, std::string_view where) {
	const std::lock_guard<std::mutex> lock(mutex_);
	if (chosen != NOT_CHOSEN && chosen == chosen_ && in_span_ > 0) {
		where_ = where;
	}
}

std::int64_t LogTally::messages() const {
	const std::lock_guard<std::mutex> lock(mutex_);
	return messages_;
}

std::vector<LogPlace> LogTally::places(std::size_t most) const {
	std::vector<LogPlace> out;
	{
		const std::lock_guard<std::mutex> lock(mutex_);
		Places all = places_;
		for (const auto &[where, messages] : before_) {
			give(all, where, messages);
		}
		give(all, where_, static_cast<double>(in_span_));
		out.reserve(all.size());
		for (const auto &[where, messages] : all) {
			out.push_back({ where, messages });
		}
	}
	std::stable_sort(out.begin(), out.end(),
			[](const LogPlace &one, const LogPlace &other) { return one.messages > other.messages; });
	if (out.size() > most) {
		out.resize(most);
	}
	return out;
}

void LogTally::clear() {
	const std::lock_guard<std::mutex> lock(mutex_);
	places_.clear();
	before_.clear();
	messages_ = 0;
	in_span_ = 0;
	where_.clear();
	// A message chosen before it must not give its place to one after it.
	++chosen_;
}

} // namespace gubbins::diagnose
