#pragma once

#include <atomic>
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
	/// Where it came from. The file and the function are empty where nothing says so.
	std::string file;
	std::int64_t line = 0;
	std::string function;
	/// The first measured frame that printed it, from 1, or 0 where none did.
	std::int64_t frame = 0;
	std::int64_t times = 1;
};

/// The errors and warnings of a run: each different one once, the first ones up to a limit, and the count of all. Any
/// thread adds, and one that prints the same in every frame allocates nothing here after the first.
class MessageList {
public:
	/// The most different messages that it keeps of those that stopped work, and as many of the others: a game that warns
	/// often hides no error.
	static constexpr std::size_t MOST_KEPT = 32;

	/// Adds `message`, whose `frame` and `times` it sets itself.
	void add(const RunMessage &message);
	/// Says that the messages from now on belong to the measured frame `frame`, or to none with 0. The main thread's.
	void open_frame(std::int64_t frame) { frame_.store(frame, std::memory_order_relaxed); }
	/// Says that the open frame was not measured after all: its number goes to the next one.
	void leave_frame_out();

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
	std::atomic<std::int64_t> frame_{ 0 };
	Found found_;
};

} // namespace gubbins::benchmark
