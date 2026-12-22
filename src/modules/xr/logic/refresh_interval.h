#pragma once

#include <cstdint>

namespace gubbins::xr {

/// The headset's refresh interval: the one authority for a headset's frame budget and for its late frames.
///
/// The refresh rate the runtime reports decides it. Where the runtime reports none, it is the shortest frame period
/// predicted in the session: a runtime may report a longer period than the display's (while it holds the game to half
/// rate, say), never a useful shorter one.
class RefreshInterval {
public:
	/// Takes the runtime's refresh rate in hertz (0 or less: not reported). Returns whether the interval changed.
	bool set_rate(double hertz);
	/// Takes one frame's predicted period in nanoseconds (0 or less: not known). Returns whether the interval changed.
	bool offer_period(std::int64_t period_ns);
	/// Forgets the session.
	void reset() { *this = RefreshInterval(); }

	/// The refresh rate the runtime reported, in hertz, or 0.
	double rate() const { return rate_; }
	/// The interval in nanoseconds, or 0 while it is not known.
	std::int64_t nanoseconds() const { return rate_ns_ > 0 ? rate_ns_ : shortest_ns_; }

private:
	/// A period shorter by less than this share of the interval (one part in a hundred) is a prediction's jitter.
	static constexpr std::int64_t JITTER_SHARE = 100;

	double rate_ = 0.0;
	std::int64_t rate_ns_ = 0;
	std::int64_t shortest_ns_ = 0;
};

/// How many refreshes passed with no new frame between two frames whose predicted display times are `advance_ns` apart,
/// on a display that refreshes each `interval_ns`; 0 for a frame on time, or where either is not known. A frame counts
/// as late from one and a half intervals, so the jitter of a prediction does not.
std::int32_t late_refreshes(std::int64_t advance_ns, std::int64_t interval_ns);

} // namespace gubbins::xr
