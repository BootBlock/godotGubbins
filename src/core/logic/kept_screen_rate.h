#pragma once

#include <cstdint>
#include <optional>
#include <utility>

namespace gubbins::logic {

/// The refresh rate of the screen, and when its reading began. It is true for that moment, and not for one before it.
struct TimedRate {
	double hz = 0.0;
	std::int64_t began_usec = 0;
};

/// The refresh rate of the screen, which the system takes long to tell and which seldom changes. It is asked for once each
/// `INTERVAL_USEC` while somebody needs it, and kept in between. One thread uses it.
///
/// `Reader` reads it: `ask(now_usec)` begins a reading, or does nothing while one is on its way, `claim()` tells once that one
/// is there, `in_force()` gives it, `read()` reads it at once, and `stop()` ends its thread, where it has one.
template <typename Reader>
class KeptScreenRate {
public:
	static constexpr std::int64_t INTERVAL_USEC = 1'500'000;
	/// After so long a time in which nobody needed the rate, it is read at once.
	static constexpr std::int64_t PAUSE_USEC = 2 * INTERVAL_USEC;

	template <typename... Arguments>
	explicit KeptScreenRate(Arguments &&...arguments) : reader_(std::forward<Arguments>(arguments)...) {}

	/// The rate that is known at `now_usec`. A caller gets a new one with its next call, so it must come more often than it uses
	/// the rate, where that is seldom.
	double hz(std::int64_t now_usec) {
		const bool was_paused = now_usec - std::exchange(called_usec_, now_usec) > PAUSE_USEC;
		claim();
		if (!kept_.has_value() || was_paused) {
			kept_ = reader_.read();
		} else if (now_usec - kept_->began_usec >= INTERVAL_USEC) {
			reader_.ask(now_usec);
			claim();
		}
		return kept_->hz;
	}

	/// Whether the kept rate was read at `usec` or later, for a judgement that an older one would make wrong. If not, it asks
	/// for a new one, and a later call knows it.
	bool is_known_since(std::int64_t usec, std::int64_t now_usec) {
		claim();
		if (!is_since(usec)) {
			reader_.ask(now_usec);
			claim();
		}
		return is_since(usec);
	}

	void stop() {
		reader_.stop();
		kept_.reset();
	}

private:
	/// A reading that was on its way while a newer one was read at once is of no use.
	void claim() {
		if (reader_.claim() && !is_since(reader_.in_force().began_usec)) {
			kept_ = reader_.in_force();
		}
	}
	bool is_since(std::int64_t usec) const { return kept_.has_value() && kept_->began_usec >= usec; }

	Reader reader_;
	std::optional<TimedRate> kept_;
	std::int64_t called_usec_ = 0;
};

} // namespace gubbins::logic
