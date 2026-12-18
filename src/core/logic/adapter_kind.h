#pragma once

#include <cstdint>
#include <limits>

namespace gubbins::logic {

/// The kinds of graphics adapter the renderer reports, in the order and with the values of the engine's
/// `RenderingDevice.DeviceType`.
enum class AdapterKind : std::int32_t {
	OTHER = 0,
	INTEGRATED_GPU = 1,
	DISCRETE_GPU = 2,
	VIRTUAL_GPU = 3,
	CPU = 4,
};

/// The `gpu_integrated` figure of an adapter of `kind` (a `RenderingDevice.DeviceType`): 1 for an integrated GPU, 0
/// for another kind the renderer names (discrete, virtual, or the processor), and NAN, unmeasured, where it names none
/// (other, or a value no kind has, as a headless run reports).
inline double integrated_gpu_figure(std::int32_t kind) {
	switch (static_cast<AdapterKind>(kind)) {
		case AdapterKind::INTEGRATED_GPU:
			return 1.0;
		case AdapterKind::DISCRETE_GPU:
		case AdapterKind::VIRTUAL_GPU:
		case AdapterKind::CPU:
			return 0.0;
		case AdapterKind::OTHER:
			break;
	}
	return std::numeric_limits<double>::quiet_NaN();
}

} // namespace gubbins::logic
