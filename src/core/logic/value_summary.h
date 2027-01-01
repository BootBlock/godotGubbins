#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace gubbins::logic {

/// What a run of samples of one figure says. A statistic that the samples cannot carry has no value.
struct ValueSummary {
	/// The samples with a value. A figure that was not measured in one of them has fewer than were taken.
	std::size_t samples = 0;
	std::optional<double> middle;
	std::optional<double> worst;
	/// The value that the worst 1 % of the samples reach or pass.
	std::optional<double> worst_share;
};

/// The fewest samples of which one in a hundred is more than a single chance: three of them are then the worst 1 %.
inline constexpr std::size_t FEWEST_FOR_SHARE = 300;

/// Sums up `samples`, where NAN is one that was not measured. Changes their order.
ValueSummary summed_up(std::vector<float> &samples, bool higher_is_worse);

} // namespace gubbins::logic
