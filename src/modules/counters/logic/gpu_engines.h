#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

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
	/// Starts a reading of the adapter `adapter`.
	void begin(AdapterLuid adapter);
	/// Adds the instance `name`'s utilisation `percent`.
	void add(std::wstring_view name, double percent);
	/// The busiest engine's load, in percent clamped to 0 to 100, or NAN where no instance was of the adapter.
	double busiest() const;
	/// The instances of the adapter added, and the names not in the instance form.
	std::size_t matched() const { return matched_; }
	std::size_t malformed() const { return malformed_; }

private:
	struct Engine {
		std::uint32_t phys = 0;
		std::uint32_t engine = 0;
		double percent = 0.0;
	};

	AdapterLuid adapter_;
	std::vector<Engine> engines_;
	std::size_t matched_ = 0;
	std::size_t malformed_ = 0;
};

} // namespace gubbins::counters
