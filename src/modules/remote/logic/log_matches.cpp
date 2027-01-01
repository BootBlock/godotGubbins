#include "modules/remote/logic/log_matches.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace gubbins::remote {

namespace {

WatchSeverity severity_of(LogKind kind) {
	return kind == LogKind::OUTPUT ? WatchSeverity::LEAST : kind == LogKind::WARNING ? WatchSeverity::WARNING : WatchSeverity::MOST;
}

/// The start of `text`, which ends with a whole character.
std::string_view start_of(std::string_view text, std::size_t most) {
	if (text.size() <= most) {
		return text;
	}
	while (most > 0 && (static_cast<unsigned char>(text[most]) & 0xC0U) == 0x80U) {
		--most;
	}
	return text.substr(0, most);
}

} // namespace

void LogMatches::add(std::uint32_t watch, std::string match, WatchSeverity least) {
	const std::lock_guard lock(mutex_);
	wanted_.push_back({ watch, std::move(match), least });
	waiting_.reserve(MOST_WAITING + wanted_.size());
	watches_.store(wanted_.size(), std::memory_order_relaxed);
}

void LogMatches::remove(std::uint32_t watch) {
	const std::lock_guard lock(mutex_);
	std::erase_if(wanted_, [watch](const Wanted &wanted) { return wanted.watch == watch; });
	std::erase_if(waiting_, [watch](const Match &match) { return match.watch == watch; });
	watches_.store(wanted_.size(), std::memory_order_relaxed);
}

void LogMatches::take(std::vector<Match> &into) {
	into.clear();
	const std::lock_guard lock(mutex_);
	into.swap(waiting_);
}

void LogMatches::look(const LogEntry &entry) {
	const std::string_view text = start_of(entry.text, MOST_LOOKED_AT);
	const std::string_view stack = start_of(entry.stack, MOST_LOOKED_AT);
	// A match without a text stands for those that are only counted.
	const std::string_view kept = entry.text.empty() ? "(an empty message)" : start_of(entry.text, READ_CHARACTERS);
	const WatchSeverity severity = severity_of(entry.kind);
	const std::lock_guard lock(mutex_);
	for (const Wanted &wanted : wanted_) {
		if (severity < wanted.least || (text.find(wanted.match) == std::string_view::npos && stack.find(wanted.match) == std::string_view::npos)) {
			continue;
		}
		const auto equal = std::find_if(waiting_.rbegin(), waiting_.rend(), [&](const Match &match) { return match.watch == wanted.watch && match.text == kept; });
		if (equal != waiting_.rend()) {
			++equal->count;
		} else if (waiting_.size() < MOST_WAITING) {
			waiting_.push_back({ wanted.watch, std::string(kept), kept.size() < entry.text.size(), 1 });
		} else {
			const auto counted = std::find_if(waiting_.rbegin(), waiting_.rend(), [&](const Match &match) { return match.watch == wanted.watch && match.text.empty(); });
			if (counted != waiting_.rend()) {
				++counted->count;
			} else {
				waiting_.push_back({ wanted.watch, {}, false, 1 });
			}
		}
	}
}

} // namespace gubbins::remote
