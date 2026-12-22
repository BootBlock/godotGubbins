#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace gubbins::gpu_passes {

/// Counts whole numbers in bins whose width grows with the number, so a rank read from it is within 1 part in 128 of
/// the exact one, whatever the size: a pass of 3 microseconds is told as finely as one of 30 milliseconds, which bins
/// of one width cannot do. A number under 64 has a bin of its own. A count in or out is O(1), and a read walks one
/// count an octave, then the bins of one octave.
class RatioHistogram {
public:
	void add(std::uint32_t value) { count(value, 1); }
	/// Takes out a value that `add` counted.
	void remove(std::uint32_t value) { count(value, -1); }

	/// The value at `rank` (0 the smallest) of those counted: its bin's middle. `rank` is below the count.
	std::uint32_t at_rank(std::size_t rank) const;

private:
	/// Each octave (a power of two) has this many bins.
	static constexpr std::uint32_t BIN_BITS = 6;
	static constexpr std::uint32_t BINS = 1u << BIN_BITS;
	/// The numbers under `BINS`, then an octave for each higher bit a number may have.
	static constexpr std::size_t OCTAVES = 32 - BIN_BITS + 1;

	static std::uint32_t octave_of(std::uint32_t value) {
		return value < BINS ? 0 : static_cast<std::uint32_t>(std::bit_width(value)) - BIN_BITS;
	}
	void count(std::uint32_t value, std::int32_t by) {
		const std::uint32_t octave = octave_of(value);
		const std::uint32_t shift = octave == 0 ? 0 : octave - 1;
		bins_[octave * BINS + ((value >> shift) & (BINS - 1))] += by;
		octaves_[octave] += by;
	}

	std::array<std::int32_t, OCTAVES * BINS> bins_{};
	std::array<std::int32_t, OCTAVES> octaves_{};
};

} // namespace gubbins::gpu_passes
