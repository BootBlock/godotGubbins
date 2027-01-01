#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace gubbins::counters {

/// A counter of the machine or of the process the counters module reads, each a figure `counter.<id>`.
enum class CounterId : std::uint8_t {
	PROCESS_CPU, ///< The process's processor time as a share of the whole machine's, in percent (a rate).
	MACHINE_CPU, ///< The whole machine's processor use, in percent (a rate).
	PROCESS_PRIVATE, ///< The process's private bytes.
	PROCESS_RESIDENT, ///< The process's resident bytes (its working set).
	GPU_LOAD, ///< The busiest engine of the game's graphics adapter, in percent (a rate).
	GPU_LOAD_OTHERS, ///< The engine of that adapter that the other processes use most, in percent of theirs alone (a rate).
	VIDEO_MEMORY_USED, ///< The video memory this process uses on the game's adapter.
	VIDEO_MEMORY_BUDGET, ///< The video memory the platform lets this process use on that adapter.
	VIDEO_MEMORY_TOTAL, ///< The adapter's dedicated video memory.
};

inline constexpr std::size_t COUNTER_COUNT = static_cast<std::size_t>(CounterId::VIDEO_MEMORY_TOTAL) + 1;

/// A set of counters, one bit a `CounterId`.
using CounterMask = std::uint32_t;

constexpr CounterMask mask_of(CounterId id) {
	return CounterMask{ 1 } << static_cast<unsigned>(id);
}

constexpr std::size_t index_of(CounterId id) {
	return static_cast<std::size_t>(id);
}

/// Every counter.
inline constexpr CounterMask ALL_COUNTERS = (CounterMask{ 1 } << COUNTER_COUNT) - 1;
/// The counters that one read of the adapter's engines gives.
inline constexpr CounterMask GPU_LOADS = mask_of(CounterId::GPU_LOAD) | mask_of(CounterId::GPU_LOAD_OTHERS);
/// The counters that are rates over the span between two reads: a reading's first after its hold begins spans time
/// it was not held for, so it is never shown.
inline constexpr CounterMask RATE_COUNTERS =
		mask_of(CounterId::PROCESS_CPU) | mask_of(CounterId::MACHINE_CPU) | GPU_LOADS;
/// The counters of the game's graphics adapter: read only where the engine names one.
inline constexpr CounterMask ADAPTER_COUNTERS = GPU_LOADS |
		mask_of(CounterId::VIDEO_MEMORY_USED) | mask_of(CounterId::VIDEO_MEMORY_BUDGET) |
		mask_of(CounterId::VIDEO_MEMORY_TOTAL);

/// Why a counter has no value: a fixed code, never a text the platform gave (which could name a path or a device).
/// The same order and meaning as `GubbinsCounters::Reason` (the engine side asserts the match).
enum class CounterReason : std::uint8_t {
	AVAILABLE, ///< It has a value.
	NOT_READ_YET, ///< Not read since it was held, or its rate has no span yet.
	PLATFORM_UNSUPPORTED, ///< The platform has no reader of it in this build.
	MODULE_OFF, ///< The counters module does not run.
	LIBRARY_MISSING, ///< A system library the read needs did not load.
	INTERFACE_MISSING, ///< The system does not offer the interface the read needs.
	COUNTER_MISSING, ///< The system has no such counter.
	CALL_FAILED, ///< A call of the platform failed (its status kept).
	NO_ADAPTER_MATCH, ///< No adapter of the platform's that renders, or more than one, has the engine's adapter's name.
	NO_RENDERING_ADAPTER, ///< The engine renders with no graphics adapter (it runs headless).
	DRIVER_GIVES_NONE, ///< The adapter's driver gives no such figure.
	NO_DRM_DEVICE, ///< No graphics device of the kernel's, or more than one, is of the engine's adapter's vendor.
	FILE_UNREADABLE, ///< A file of the system's that holds it could not be read.
	PARSE_FAILED, ///< A file of the system's that holds it was not in the form expected.
	NOT_ON_PLATFORM, ///< The platform has no such measure at all.
};

inline constexpr std::size_t REASON_COUNT = static_cast<std::size_t>(CounterReason::NOT_ON_PLATFORM) + 1;

/// The English text of `reason`, a translation key with a `{status}` placeholder where the reason keeps the
/// platform's status: never a path or a device's name. Empty for `AVAILABLE`.
std::string_view reason_key(CounterReason reason);

/// One counter's value, or why it has none and the platform's status where a call failed (a PDH status, an HRESULT,
/// an errno; 0 for none).
struct CounterValue {
	double value = std::numeric_limits<double>::quiet_NaN();
	CounterReason reason = CounterReason::NOT_READ_YET;
	std::int64_t status = 0;

	bool available() const { return reason == CounterReason::AVAILABLE; }
};

/// One reading of every counter: each a value, or NAN with why it has none.
struct CounterReading {
	std::array<CounterValue, COUNTER_COUNT> values{};

	const CounterValue &operator[](CounterId id) const { return values[index_of(id)]; }

	/// Sets `id` to `value`; a value that is not finite reads as a parse failure, never a number.
	void set(CounterId id, double value);
	/// Sets `id` to no value, for `reason` with the platform's `status`.
	void fail(CounterId id, CounterReason reason, std::int64_t status = 0);
	/// Sets each counter of `mask` to no value, for `reason`.
	void fail_all(CounterMask mask, CounterReason reason, std::int64_t status = 0);
	/// Forgets each counter of `mask`: not read yet.
	void forget(CounterMask mask) { fail_all(mask, CounterReason::NOT_READ_YET); }
};

/// The counters its readers hold: a count of holds a counter, so a counter is read while any reader holds it, and the
/// counters whose hold began since they were last taken (`take_begun`), whose next reading starts their span afresh.
/// The main thread's.
class HoldMask {
public:
	/// Holds each counter of `mask` once more.
	void hold(CounterMask mask);
	/// Lets go of one hold of each counter of `mask`; a counter not held stays not held.
	void release(CounterMask mask);
	/// The counters held now.
	CounterMask held() const { return held_; }
	/// The counters whose hold began since the last take.
	CounterMask begun() const { return begun_; }
	/// The counters whose hold began since the last take, and forgets them.
	CounterMask take_begun();

private:
	std::array<std::uint32_t, COUNTER_COUNT> counts_{};
	CounterMask held_ = 0;
	CounterMask begun_ = 0;
};

/// The first reading of each rate after its hold begins, which is never shown: the span it closes began before the
/// hold (or with no earlier reading), so it only sets the span's start. A reading that failed sets none, so the next
/// is still the first. The worker's.
class RateDiscard {
public:
	/// The rates of `begun` start a span afresh at their next reading.
	void restart(CounterMask begun) { pending_ |= begun & RATE_COUNTERS; }
	/// Turns the first reading of each pending rate in `read` (the counters just read) into not read yet, and leaves
	/// a failure as it is (still pending).
	void apply(CounterMask read, CounterReading &reading);
	/// The rates whose next reading is discarded.
	CounterMask pending() const { return pending_; }

private:
	CounterMask pending_ = 0;
};

/// What the main thread hands the worker with an ask: the counters to read, those whose span starts afresh, and the
/// game's graphics adapter.
struct CounterRequest {
	CounterMask mask = 0;
	CounterMask begun = 0;
	/// The engine's adapter's name (`RenderingServer.get_video_adapter_name`), compared with the platform's adapters
	/// and never shown, written out or stored; empty where the engine renders with none.
	std::wstring_view adapter_name;
	/// The engine's adapter's vendor (`RenderingServer.get_video_adapter_vendor`), where a platform finds the adapter
	/// by its vendor (Linux's graphics devices name no adapter); never shown, written out or stored.
	std::wstring_view adapter_vendor;
};

} // namespace gubbins::counters
