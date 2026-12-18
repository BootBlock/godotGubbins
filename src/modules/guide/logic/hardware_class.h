#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace gubbins::guide {

/// The tier of a machine's physical memory, in GiB: the smallest of 4, 8, 16, 32, 64, 128 and 256 that holds it (the
/// operating system reports a little less than the memory fitted, so 16 GiB fitted reads as 16), 512 above, and
/// nothing for an unknown reading (below 1). A class, never the exact figure.
std::optional<int> memory_tier_gib(std::int64_t physical_bytes);

/// The vendor a processor's or a graphics adapter's name or vendor string names (`AMD`, `Intel`, `NVIDIA`, `Apple`,
/// `Qualcomm`, `ARM`, `Imagination`, `Microsoft`, `Mesa`), matched without regard to case, or `other`: a class, never
/// the model.
std::string_view hardware_vendor(std::string_view name);

} // namespace gubbins::guide
