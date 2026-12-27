#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace gubbins::xr_layer {

/// The calls the layer times.
enum class Call : std::uint8_t { WAIT_FRAME, BEGIN_FRAME, END_FRAME, SYNC_ACTIONS };
inline constexpr std::size_t CALL_COUNT = 4;

/// One call's time: its start and its length in nanoseconds on `std::chrono::steady_clock`.
struct CallTime {
	std::atomic<std::int64_t> start_ns{ 0 };
	std::atomic<std::int64_t> length_ns{ 0 };
};

/// The newest times of one call and its totals. OpenXR lets one thread at a time make each of these calls, so a ring
/// has one writer; a reader in the same process takes `count` first and passes over a time the writer has since
/// written again.
struct CallRing {
	static constexpr std::size_t ROOM = 256;
	std::atomic<std::uint64_t> count{ 0 };
	std::atomic<std::int64_t> total_ns{ 0 };
	std::atomic<std::int64_t> worst_ns{ 0 };
	std::array<CallTime, ROOM> times;

	void add(std::int64_t start_ns, std::int64_t length_ns) {
		const std::uint64_t index = count.load(std::memory_order_relaxed);
		CallTime &time = times[index % ROOM];
		time.start_ns.store(start_ns, std::memory_order_relaxed);
		time.length_ns.store(length_ns, std::memory_order_relaxed);
		total_ns.fetch_add(length_ns, std::memory_order_relaxed);
		if (length_ns > worst_ns.load(std::memory_order_relaxed)) {
			worst_ns.store(length_ns, std::memory_order_relaxed);
		}
		count.store(index + 1, std::memory_order_release);
	}
};

/// What `gubbins_xr_layer_times` gives a reader in the same process.
struct CallTimes {
	static constexpr std::uint32_t VERSION = 1;
	std::uint32_t version = VERSION;
	std::array<CallRing, CALL_COUNT> rings;

	CallRing &ring(Call call) { return rings[static_cast<std::size_t>(call)]; }
};

} // namespace gubbins::xr_layer
