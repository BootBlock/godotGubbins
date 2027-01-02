#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/logic/bands.h"
#include "core/logic/pace.h"

namespace gubbins::logic {

/// The state of the frame in one word.
enum class FrameState : std::uint8_t {
	MEASURING, ///< No frame is timed yet.
	NO_BUDGET, ///< The frames are timed, and nothing says how long one may take.
	ON_TIME, ///< The frames are on time, and leave room.
	HELD, ///< A cap holds the game's pace, no frame is far behind it, and the work leaves room.
	TIGHT, ///< The mean frame is on time, and it or the work leaves little room.
	UNEVEN, ///< The mean frame is on time, and the slowest frames are not.
	OVER, ///< The mean frame is past its budget, or the work alone where a cap holds the frame.
};

/// How many states there are.
inline constexpr std::size_t FRAME_STATES = static_cast<std::size_t>(FrameState::OVER) + 1;

/// The share of the frames that count as the slowest.
inline constexpr double SLOWEST_SHARE = 0.01;

/// The times that the state is judged by, in milliseconds. NAN before the first frame.
struct FrameTimes {
	double mean_ms = 0.0;
	/// The mean of the slowest frames (`SLOWEST_SHARE`).
	double slowest_ms = 0.0;
	/// The mean work of the main thread, and the part of it in the physics and the process step.
	double work_ms = 0.0;
	double scripts_ms = 0.0;
};

/// The state of the frame against `budget_ms` (NAN for none). The one rule for every view and every answer.
///
/// A game that a cap holds is judged by its work, because the wait for the cap is no cost of the game, also where the cap is
/// slower than the budget. Its slowest frames may then take as long as the cap does.
constexpr FrameState frame_state(const FrameTimes &times, const Pace &pace, double budget_ms, double warning_share) {
	if (!(times.mean_ms > 0.0)) {
		return FrameState::MEASURING;
	}
	const bool has_budget = budget_ms > 0.0;
	const double warning_ms = budget_ms * warning_share;
	if (pace.held()) {
		const double work_ms = pace.certain_work_ms(times.work_ms, times.scripts_ms);
		if (has_budget && work_ms > budget_ms) {
			return FrameState::OVER;
		}
		const bool is_late = !within_cap(times.slowest_ms, pace.cap_ms) && !(has_budget && times.slowest_ms <= budget_ms);
		if (is_late) {
			return FrameState::UNEVEN;
		}
		return has_budget && work_ms > warning_ms ? FrameState::TIGHT : FrameState::HELD;
	}
	if (!has_budget) {
		return FrameState::NO_BUDGET;
	}
	if (times.mean_ms > budget_ms) {
		return FrameState::OVER;
	}
	if (times.slowest_ms > budget_ms) {
		return FrameState::UNEVEN;
	}
	return times.mean_ms > warning_ms || times.work_ms > warning_ms ? FrameState::TIGHT : FrameState::ON_TIME;
}

/// The words of `state`, which a view translates.
constexpr const char *words_of(FrameState state) {
	constexpr std::array<const char *, FRAME_STATES> WORDS{ "Measuring", "No budget", "On time", "Held by a cap", "Little time left", "Uneven", "Over budget" };
	return WORDS[static_cast<std::size_t>(state)];
}

/// What `state` means, as a sentence that a view translates. Empty where its words say it all.
constexpr const char *meaning_of(FrameState state) {
	constexpr std::array<const char *, FRAME_STATES> MEANINGS{ "", "", "The game has time to spare.", "Each frame is on time.",
		"The work almost fills the frame.", "Some frames take much longer.", "The mean frame takes too long." };
	return MEANINGS[static_cast<std::size_t>(state)];
}

/// The colour that `state` is shown in, as a band.
constexpr Band band_of(FrameState state) {
	switch (state) {
		case FrameState::OVER:
			return Band::BAD;
		case FrameState::UNEVEN:
		case FrameState::TIGHT:
			return Band::WARNING;
		case FrameState::ON_TIME:
		case FrameState::HELD:
			return Band::GOOD;
		case FrameState::MEASURING:
		case FrameState::NO_BUDGET:
			break;
	}
	return Band::NONE;
}

/// The state with what it was judged by.
struct FrameReading {
	FrameState state = FrameState::MEASURING;
	FrameTimes times;
	double budget_ms = 0.0;
	Pace pace;
};

} // namespace gubbins::logic
