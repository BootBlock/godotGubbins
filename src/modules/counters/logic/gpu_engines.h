#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

#include "modules/counters/logic/counter_reading.h"

namespace gubbins::counters {

/// A graphics adapter's locally unique id, as Windows gives it (`LUID`: a high and a low part).
struct AdapterLuid {
	std::uint32_t high = 0;
	std::uint32_t low = 0;

	friend bool operator==(const AdapterLuid &, const AdapterLuid &) = default;
};

/// What the name of an instance of Windows' `GPU Engine` counter says:
/// `pid_<pid>_luid_0x<high>_0x<low>_phys_<n>_eng_<n>_engtype_<type>`.
struct GpuEngineInstance {
	std::uint32_t pid = 0;
	AdapterLuid luid;
	/// The physical adapter of a linked adapter, and the engine on it.
	std::uint32_t phys = 0;
	std::uint32_t engine = 0;
	/// The engine's type (`3D`, `Copy`, `VideoDecode`), a view into the name.
	std::wstring_view type;
};

/// The instance `name` names, or nothing where it is not in that form.
std::optional<GpuEngineInstance> parse_gpu_engine_instance(std::wstring_view name);

/// Whether the platform's adapter description `platform` names the adapter the engine names `engine`: the same text
/// once spaces and NULs at either end are trimmed. An empty name matches nothing.
bool same_adapter_name(std::wstring_view platform, std::wstring_view engine);

/// The load of one adapter's busiest engine from one reading of every `GPU Engine` instance, as Task Manager counts
/// it: each engine's utilisation summed over the processes using it, and the most of those. Instances of another
/// adapter are ignored, and a name not in the instance form counted and ignored. Its room is kept between readings,
/// so a reading allocates only past the most engines seen.
class GpuEngineLoad {
public:
	/// Starts a reading of the adapter `adapter`, for the process `own_pid`.
	void begin(AdapterLuid adapter, std::uint32_t own_pid);
	/// Adds the instance `name`'s utilisation `percent`.
	void add(std::wstring_view name, double percent);
	/// The busiest engine's load, in percent clamped to 0 to 100, or NAN where no instance was of the adapter.
	double busiest() const;
	/// The same of the other processes alone: the engine that they use most, without the use of `own_pid`.
	double busiest_of_others() const;
	/// The instances of the adapter added, and the names not in the instance form.
	std::size_t matched() const { return matched_; }
	std::size_t malformed() const { return malformed_; }

private:
	struct Engine {
		std::uint32_t phys = 0;
		std::uint32_t engine = 0;
		double percent = 0.0;
		double others = 0.0;
	};

	double most(double Engine::*share) const;

	AdapterLuid adapter_;
	std::uint32_t own_pid_ = 0;
	std::vector<Engine> engines_;
	std::size_t matched_ = 0;
	std::size_t malformed_ = 0;
};

/// What one read of every `GPU Engine` instance gave (the query's collection, then `PdhGetFormattedCounterArray`).
enum class EngineArrayStatus : std::uint8_t {
	READ, ///< The instances were read.
	NO_SPAN_YET, ///< The counter has been collected once only, so its rate has no span yet.
	NO_DATA, ///< The system gives no instance of it (no driver gives the counter).
	CALL_FAILED, ///< A call failed (its status kept).
};

/// One read of every `GPU Engine` instance: how it went, the platform's status where a call failed (0 for none), and
/// whether every instance read had a value (one new since the last collection has none yet).
struct EngineArrayRead {
	EngineArrayStatus status = EngineArrayStatus::READ;
	std::int64_t platform_status = 0;
	bool every_valid = true;
};

/// The load `id` (one of `GPU_LOADS`) of one read of the instances, into `reading`: that of `load` (the adapter's
/// instances that read added), or why there is none. Decided by this read alone, never by what an earlier read left in
/// `reading`, so a read that failed once never keeps the counter failed.
void put_gpu_load(const EngineArrayRead &read, const GpuEngineLoad &load, CounterId id, CounterReading &reading);

/// Fills `items`, a buffer that keeps its room and only grows, through `call(bytes, buffer)`: a platform call that
/// fills `buffer` (`bytes` bytes of room; null for none) or answers `more_data` with the bytes it needs in `bytes`, as
/// PDH's array calls do. Where the room is short, the size is asked again with no buffer and a size of 0, since PDH's
/// answer to a short buffer that is not empty cannot be relied on; the buffer grows to it in whole items (an item's
/// alignment kept for what the call writes after the items), and the call is made again. What it reads can grow
/// between two calls, so it calls at most `attempts` times with a buffer. The last call's status.
template <typename Item, typename Status, typename Call>
Status read_growing_array(std::vector<Item> &items, Status more_data, int attempts, Call &&call) {
	Status status = more_data;
	for (int attempt = 0; attempt < attempts; ++attempt) {
		const std::size_t room = items.size() * sizeof(Item);
		auto bytes = static_cast<std::uint32_t>(std::min<std::size_t>(room, std::numeric_limits<std::uint32_t>::max()));
		status = call(bytes, items.empty() ? nullptr : items.data());
		if (status != more_data) {
			return status;
		}
		if (room != 0) {
			bytes = 0;
			status = call(bytes, static_cast<Item *>(nullptr));
			if (status != more_data) {
				return status;
			}
		}
		const std::size_t needed = (static_cast<std::size_t>(bytes) + sizeof(Item) - 1) / sizeof(Item);
		if (needed > items.size()) {
			items.resize(needed);
		}
	}
	return status;
}

} // namespace gubbins::counters
