#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/node_text.h"
#include "modules/remote/logic/watch_plan.h"

namespace gubbins::remote {

/// The messages that a watch waits for. Any thread that prints gives it each one, and the main thread takes those that fit
/// once a frame. While there is no watch, a message costs one look at a number.
class LogMatches {
public:
	/// What it looks at of a message and of its stack.
	static constexpr std::size_t MOST_LOOKED_AT = 2'000;
	/// The different messages of a watch that wait for the main thread. More are only counted.
	static constexpr std::size_t MOST_WAITING = 64;

	struct Match {
		std::uint32_t watch = 0;
		/// The first `READ_CHARACTERS` of the message. Empty for messages that are only counted.
		std::string text;
		bool is_cut = false;
		std::int64_t count = 1;
	};

	/// The main thread's: waits for messages that have `match` in them or in their stack, and matter at least as `least`.
	void add(std::uint32_t watch, std::string match, WatchSeverity least);
	void remove(std::uint32_t watch);
	/// The main thread's: gives in `into` what came since the last call.
	void take(std::vector<Match> &into);

	bool has_watch() const { return watches_.load(std::memory_order_relaxed) > 0; }
	/// Any thread's, for each message while there is a watch.
	void look(const LogEntry &entry);

private:
	/// The place in `waiting_` of an equal message, or its size.
	std::size_t place_of(std::uint32_t watch, std::string_view text, std::size_t hash) const;

	struct Wanted {
		std::uint32_t watch = 0;
		std::string match;
		WatchSeverity least = WatchSeverity::LEAST;
		/// Its messages in `waiting_` with a text.
		std::size_t waiting = 0;
	};

	std::atomic<std::size_t> watches_{ 0 };
	std::mutex mutex_;
	std::vector<Wanted> wanted_;
	std::vector<Match> waiting_;
	/// The hash of each waiting text, so a flood of different messages compares numbers and few texts.
	std::vector<std::size_t> hashes_;
};

} // namespace gubbins::remote
