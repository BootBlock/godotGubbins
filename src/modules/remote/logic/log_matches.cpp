#include "modules/remote/logic/log_matches.h"

#include <algorithm>
#include <functional>
#include <optional>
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
	waiting_.reserve((MOST_WAITING + 1) * wanted_.size());
	hashes_.reserve(waiting_.capacity());
	watches_.store(wanted_.size(), std::memory_order_relaxed);
}

void LogMatches::remove(std::uint32_t watch) {
	const std::lock_guard lock(mutex_);
	std::erase_if(wanted_, [watch](const Wanted &wanted) { return wanted.watch == watch; });
	std::erase_if(waiting_, [watch](const Match &match) { return match.watch == watch; });
	hashes_.clear();
	for (const Match &match : waiting_) {
		hashes_.push_back(std::hash<std::string_view>{}(match.text));
	}
	watches_.store(wanted_.size(), std::memory_order_relaxed);
}

void LogMatches::take(std::vector<Match> &into) {
	into.clear();
	const std::lock_guard lock(mutex_);
	into.swap(waiting_);
	hashes_.clear();
	for (Wanted &wanted : wanted_) {
		wanted.waiting = 0;
	}
}

std::size_t LogMatches::place_of(std::uint32_t watch, std::string_view text, std::size_t hash) const {
	for (std::size_t place = waiting_.size(); place-- > 0;) {
		if (hashes_[place] == hash && waiting_[place].watch == watch && waiting_[place].text == text) {
			return place;
		}
	}
	return waiting_.size();
}

void LogMatches::look(const LogEntry &entry) {
	const std::string_view text = start_of(entry.text, MOST_LOOKED_AT);
	const std::string_view stack = start_of(entry.stack, MOST_LOOKED_AT);
	// A match without a text stands for those that are only counted.
	const std::string_view kept = entry.text.empty() ? "(an empty message)" : start_of(entry.text, READ_CHARACTERS);
	const WatchSeverity severity = severity_of(entry.kind);
	std::optional<std::size_t> hash;
	const std::lock_guard lock(mutex_);
	for (Wanted &wanted : wanted_) {
		if (severity < wanted.least || (text.find(wanted.match) == std::string_view::npos && stack.find(wanted.match) == std::string_view::npos)) {
			continue;
		}
		hash = hash.has_value() ? hash : std::hash<std::string_view>{}(kept);
		if (const std::size_t equal = place_of(wanted.watch, kept, *hash); equal < waiting_.size()) {
			++waiting_[equal].count;
		} else if (wanted.waiting < MOST_WAITING) {
			waiting_.push_back({ wanted.watch, std::string(kept), kept.size() < entry.text.size(), 1 });
			hashes_.push_back(*hash);
			++wanted.waiting;
		} else {
			const std::size_t none = std::hash<std::string_view>{}({});
			if (const std::size_t counted = place_of(wanted.watch, {}, none); counted < waiting_.size()) {
				++waiting_[counted].count;
			} else {
				waiting_.push_back({ wanted.watch, {}, false, 1 });
				hashes_.push_back(none);
			}
		}
	}
}

} // namespace gubbins::remote
