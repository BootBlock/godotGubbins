#pragma once

#include <chrono>
#include <cstdint>

namespace gubbins::pitwall {

/// What the processes of a game have done since their start.
struct ProcessWork {
	std::chrono::nanoseconds processor{ 0 };
	std::uint64_t read_bytes = 0;
};

/// Tells from the work of a game that does not answer whether it still loads. It cannot tell a long load from a loop
/// without an end, so it only says when the game last had work.
class WorkMeter {
public:
	using Time = std::chrono::steady_clock::time_point;

	/// The shortest time that is compared. The system counts the processor time in steps of about 16 ms.
	static constexpr std::chrono::milliseconds SPAN{ 1'000 };
	/// A game has work where it uses this share of one core, or reads so much of its files. The sound and the other threads of a
	/// game that waits for a lock stay below.
	static constexpr std::int64_t BUSY_PARTS_OF_100 = 5;
	static constexpr std::int64_t BUSY_BYTES_A_SECOND = 100'000;

	explicit WorkMeter(Time began) : looked_(began), busy_(began) {}

	/// Takes the work until `now`. It is passed over sooner than `SPAN` after the last one.
	void add(const ProcessWork &work, Time now);
	bool has_looked() const { return has_looked_; }
	/// The work at the last look.
	const ProcessWork &work() const { return work_; }
	/// How long before the last look the game last had work.
	std::chrono::milliseconds quiet() const { return std::chrono::duration_cast<std::chrono::milliseconds>(looked_ - busy_); }

private:
	ProcessWork work_;
	bool has_looked_ = false;
	Time looked_;
	Time busy_;
};

} // namespace gubbins::pitwall
