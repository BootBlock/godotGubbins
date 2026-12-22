#include "modules/gpu_passes/logic/ratio_histogram.h"

namespace gubbins::gpu_passes {

std::uint32_t RatioHistogram::at_rank(std::size_t rank) const {
	auto left = static_cast<std::int64_t>(rank);
	for (std::uint32_t octave = 0; octave < OCTAVES; ++octave) {
		if (left >= octaves_[octave]) {
			left -= octaves_[octave];
			continue;
		}
		for (std::uint32_t bin = 0; bin < BINS; ++bin) {
			left -= bins_[octave * BINS + bin];
			if (left >= 0) {
				continue;
			}
			if (octave == 0) {
				return bin;
			}
			const std::uint32_t shift = octave - 1;
			return ((BINS + bin) << shift) + ((1u << shift) >> 1);
		}
	}
	return 0;
}

} // namespace gubbins::gpu_passes
