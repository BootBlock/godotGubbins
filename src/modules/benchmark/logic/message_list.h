#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "core/logic/log_kind.h"

namespace gubbins::benchmark {

/// A message that the game printed during a run, however often.
struct RunMessage {
	logic::LogKind kind = logic::LogKind::OUTPUT;
	std::string text;
	/// Where it came from, such as "res://boat.gd:41 _process", or empty.
	std::string place;
	/// The engine's number of the frame that printed it first.
	std::uint64_t frame = 0;
	std::int64_t times = 1;
};

/// The errors and warnings of a run: each different one once, the first ones up to a limit, and the count of all. Any
/// thread adds, and one that prints the same in every frame allocates nothing here after the first.
class MessageList {
public:
	/// The most different messages that it keeps.
	static constexpr std::size_t MOST_KEPT = 32;

	void add(logic::LogKind kind, const std::string &text, const std::string &place, std::uint64_t frame);
	void clear();

	/// What it holds now, a copy.
	struct Found {
		std::vector<RunMessage> kept;
		/// Those of the messages past the limit.
		std::int64_t not_kept = 0;
		/// Whether work of the game did not run: an error stopped a script, or a shader did not compile.
		bool work_failed = false;
	};
	Found found() const;

private:
	mutable std::mutex lock_;
	Found found_;
};

} // namespace gubbins::benchmark
