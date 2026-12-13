#pragma once

#include <cstdint>

namespace gubbins::logic {

/// How a value stands against its budget, for the colour a row or a graph shows it in.
enum class Band : std::uint8_t {
	NONE, ///< No budget to judge by, or a value that is not a number.
	GOOD, ///< Comfortably inside the budget.
	WARNING, ///< Inside the budget, but past its warning share.
	BAD, ///< Past the budget.
};

/// The band of `value` against `budget`. Where `higher_is_worse` (milliseconds, bytes, counts), a value up to
/// `budget * warning_share` is good, up to `budget` a warning, and past it bad. Otherwise (frames a second), a value of
/// at least `budget / warning_share` is good, at least `budget` a warning, and below it bad. Each boundary belongs to
/// the better band. NONE when the value or the budget is not a number, the budget is not above 0, or `warning_share`
/// is not in (0, 1].
constexpr Band band_of(double value, double budget, double warning_share, bool higher_is_worse) {
	// `x != x` is the NaN test that is constant-evaluable (std::isnan is not, before C++23).
	if (value != value || budget != budget || !(budget > 0.0) || !(warning_share > 0.0) || !(warning_share <= 1.0)) {
		return Band::NONE;
	}
	if (higher_is_worse) {
		if (value <= budget * warning_share) {
			return Band::GOOD;
		}
		return value <= budget ? Band::WARNING : Band::BAD;
	}
	if (value >= budget / warning_share) {
		return Band::GOOD;
	}
	return value >= budget ? Band::WARNING : Band::BAD;
}

} // namespace gubbins::logic
