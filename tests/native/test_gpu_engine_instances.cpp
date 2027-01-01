// Pins the reading of Windows' GPU Engine instances, as Task Manager counts a GPU's load. The regressions each
// catches: an instance's name misread (its LUID's parts swapped, a decimal LUID, a field past 32 bits accepted); the
// processes using one engine not summed, or engines summed together rather than the busiest taken; another adapter's
// engines counted; a malformed name counted as an engine; no instance of the adapter read as 0 % rather than unknown;
// a load past 100 % unclamped; the engine's adapter matched by a different name, or any adapter matched by an empty
// one; a GPU load that keeps an earlier read's failure after a read that succeeded (the slot the worker reads into
// keeps its last reasons); an array buffer grown to the size PDH answers for a short buffer, which is unreliable, or
// shrunk; and the engine's adapter guessed where two adapters have its name.
#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

#include "modules/counters/logic/gpu_engines.h"
#include "modules/counters/logic/only_match.h"

using gubbins::counters::AdapterLuid;
using gubbins::counters::CounterId;
using gubbins::counters::CounterReading;
using gubbins::counters::CounterReason;
using gubbins::counters::EngineArrayRead;
using gubbins::counters::EngineArrayStatus;
using gubbins::counters::GpuEngineInstance;
using gubbins::counters::GpuEngineLoad;
using gubbins::counters::OnlyMatch;
using gubbins::counters::parse_gpu_engine_instance;
using gubbins::counters::put_gpu_load;
using gubbins::counters::read_growing_array;
using gubbins::counters::same_adapter_name;

namespace {

constexpr AdapterLuid OURS{ 0x0, 0xD1F3 };
constexpr AdapterLuid THEIRS{ 0x0, 0xA001 };

} // namespace

TEST_CASE("an instance's name is read field by field") {
	const std::optional<GpuEngineInstance> instance =
			parse_gpu_engine_instance(L"pid_1234_luid_0x00000001_0x0000D1F3_phys_0_eng_3_engtype_VideoDecode");
	REQUIRE(instance.has_value());
	CHECK(instance->pid == 1234);
	CHECK(instance->luid == AdapterLuid{ 0x1, 0xD1F3 });
	CHECK(instance->phys == 0);
	CHECK(instance->engine == 3);
	CHECK(instance->type == L"VideoDecode");
	const std::optional<GpuEngineInstance> lower =
			parse_gpu_engine_instance(L"pid_8_luid_0x0_0xd1f3_phys_1_eng_12_engtype_3D");
	REQUIRE(lower.has_value());
	CHECK(lower->luid == OURS);
	CHECK(lower->phys == 1);
	CHECK(lower->engine == 12);
}

TEST_CASE("a name not in the instance form is no instance") {
	CHECK_FALSE(parse_gpu_engine_instance(L"").has_value());
	CHECK_FALSE(parse_gpu_engine_instance(L"_Total").has_value());
	CHECK_FALSE(parse_gpu_engine_instance(L"pid__luid_0x0_0x1_phys_0_eng_0_engtype_3D").has_value());
	CHECK_FALSE(parse_gpu_engine_instance(L"pid_1_luid_0x0_phys_0_eng_0_engtype_3D").has_value());
	CHECK_FALSE(parse_gpu_engine_instance(L"pid_1_luid_0x0_0x1_phys_0_eng_0").has_value());
	CHECK_FALSE(parse_gpu_engine_instance(L"pid_1_luid_0x1FFFFFFFF_0x1_phys_0_eng_0_engtype_3D").has_value());
	CHECK_FALSE(parse_gpu_engine_instance(L"pid_99999999999_luid_0x0_0x1_phys_0_eng_0_engtype_3D").has_value());
}

TEST_CASE("each engine sums its processes, and the busiest engine is the load") {
	GpuEngineLoad load;
	load.begin(OURS, 10);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 30.0);
	load.add(L"pid_11_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 25.0);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_1_engtype_Copy", 40.0);
	load.add(L"pid_12_luid_0x0_0xD1F3_phys_1_eng_0_engtype_3D", 50.0); // another physical adapter's engine 0
	CHECK(load.matched() == 4);
	CHECK(load.busiest() == doctest::Approx(55.0));
	CHECK(load.busiest_of_others() == doctest::Approx(50.0)); // none of what process 10 uses
}

TEST_CASE("another adapter's engines and malformed names are ignored") {
	GpuEngineLoad load;
	load.begin(OURS, 10);
	load.add(L"pid_10_luid_0x0_0xA001_phys_0_eng_0_engtype_3D", 90.0);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 20.0);
	load.add(L"not an engine", 100.0);
	CHECK(load.matched() == 1);
	CHECK(load.malformed() == 1);
	CHECK(load.busiest() == doctest::Approx(20.0));
	load.begin(THEIRS, 10);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 20.0);
	CHECK(std::isnan(load.busiest())); // no instance of the adapter: unknown, never 0 %
}

TEST_CASE("a reading starts afresh, a load is clamped and a negative or unknown value counts as idle") {
	GpuEngineLoad load;
	load.begin(OURS, 10);
	load.add(L"pid_1_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 80.0);
	load.add(L"pid_2_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 70.0);
	CHECK(load.busiest() == doctest::Approx(100.0));
	load.begin(OURS, 10);
	load.add(L"pid_1_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", -5.0);
	load.add(L"pid_2_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", std::nan(""));
	CHECK(load.matched() == 2);
	CHECK(load.busiest() == doctest::Approx(0.0));
}

TEST_CASE("the engine's adapter is matched by its whole name, trimmed") {
	CHECK(same_adapter_name(L"NVIDIA GeForce RTX 4070", L"NVIDIA GeForce RTX 4070"));
	CHECK(same_adapter_name(L"  AMD Radeon RX 7800 XT ", L"AMD Radeon RX 7800 XT"));
	CHECK_FALSE(same_adapter_name(L"NVIDIA GeForce RTX 4070 Ti", L"NVIDIA GeForce RTX 4070"));
	CHECK_FALSE(same_adapter_name(L"Microsoft Basic Render Driver", L"NVIDIA GeForce RTX 4070"));
	CHECK_FALSE(same_adapter_name(L"", L""));
	CHECK_FALSE(same_adapter_name(L"Microsoft Basic Render Driver", L"   "));
}

TEST_CASE("a GPU load read after a failed one is the new read's, never the old failure") {
	GpuEngineLoad load;
	load.begin(OURS, 10);
	load.add(L"pid_1_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 42.0);
	for (const CounterReason earlier : { CounterReason::CALL_FAILED, CounterReason::DRIVER_GIVES_NONE }) {
		CounterReading reading;
		reading.fail(CounterId::GPU_LOAD, earlier, 5);
		put_gpu_load(EngineArrayRead{}, load, CounterId::GPU_LOAD, reading);
		CHECK(reading[CounterId::GPU_LOAD].available());
		CHECK(reading[CounterId::GPU_LOAD].value == doctest::Approx(42.0));
	}
}

TEST_CASE("a GPU load read that gave no value says why from that read alone") {
	GpuEngineLoad load;
	load.begin(OURS, 10);
	load.add(L"pid_1_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 42.0);
	CounterReading reading;
	reading.set(CounterId::GPU_LOAD, 10.0);
	put_gpu_load(EngineArrayRead{ EngineArrayStatus::CALL_FAILED, -7, true }, load, CounterId::GPU_LOAD, reading);
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::CALL_FAILED);
	CHECK(reading[CounterId::GPU_LOAD].status == -7);
	put_gpu_load(EngineArrayRead{ EngineArrayStatus::NO_DATA, 0, true }, load, CounterId::GPU_LOAD, reading);
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::DRIVER_GIVES_NONE);
	put_gpu_load(EngineArrayRead{ EngineArrayStatus::NO_SPAN_YET, 0, true }, load, CounterId::GPU_LOAD, reading);
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::NOT_READ_YET);
	GpuEngineLoad none;
	none.begin(THEIRS, 10);
	put_gpu_load(EngineArrayRead{}, none, CounterId::GPU_LOAD, reading);
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::DRIVER_GIVES_NONE); // no instance of the adapter
	put_gpu_load(EngineArrayRead{ EngineArrayStatus::READ, 0, false }, none, CounterId::GPU_LOAD, reading);
	CHECK(reading[CounterId::GPU_LOAD].reason == CounterReason::NOT_READ_YET); // one had no value yet
}

namespace {

constexpr long FILLED = 0;
constexpr long MORE_DATA = 1;

/// A PDH array call as Microsoft documents it: a size of 0 is answered with the size needed; a short buffer that is
/// not empty with a size that is wrong (here half the room given); a buffer with room is filled. The instances can
/// grow between calls: by `growth` bytes after the first call that asks the size, or after each where they keep
/// growing; or fall to `needed_after_short` bytes (where not 0) once a short buffer was given.
struct FakeArray {
	std::uint32_t needed = 0;
	std::uint32_t growth = 0;
	bool keeps_growing = false;
	int buffer_calls = 0;
	std::uint32_t needed_after_short = 0;

	long operator()(std::uint32_t &bytes, std::uint64_t *buffer) {
		if (bytes == 0 && buffer == nullptr) {
			bytes = needed;
			needed += growth;
			if (!keeps_growing) {
				growth = 0;
			}
			return MORE_DATA;
		}
		++buffer_calls;
		if (bytes < needed) {
			bytes /= 2;
			if (needed_after_short != 0) {
				needed = needed_after_short;
			}
			return MORE_DATA;
		}
		bytes = needed;
		return FILLED;
	}
};

} // namespace

TEST_CASE("an array buffer grows to the size asked with no buffer, never to a short buffer's answer") {
	std::vector<std::uint64_t> items(4); // 32 bytes: short
	FakeArray call{ 200, 0, false, 0 };
	CHECK(read_growing_array(items, MORE_DATA, 3, call) == FILLED);
	CHECK(items.size() * sizeof(std::uint64_t) >= 200);
	CHECK(call.buffer_calls == 2);
}

TEST_CASE("an empty array buffer is sized by its first call, and grown again where the instances grew") {
	std::vector<std::uint64_t> items;
	FakeArray call{ 100, 64, false, 0 };
	// The first call, with no buffer, answers 100; the instances then grow to 164, so the next asks again.
	CHECK(read_growing_array(items, MORE_DATA, 3, call) == FILLED);
	CHECK(items.size() * sizeof(std::uint64_t) >= 164);
}

TEST_CASE("an array buffer never shrinks, and a size that keeps growing gives up after the attempts") {
	std::vector<std::uint64_t> items(64);
	FakeArray small{ 16, 0, false, 0 };
	CHECK(read_growing_array(items, MORE_DATA, 3, small) == FILLED);
	CHECK(items.size() == 64);
	// The instances fall below the room between the short call and the size's: the room is kept for the next reading.
	std::vector<std::uint64_t> kept(8);
	FakeArray fell{ 100, 0, false, 0, 40 };
	CHECK(read_growing_array(kept, MORE_DATA, 3, fell) == FILLED);
	CHECK(kept.size() == 8);
	std::vector<std::uint64_t> chased;
	FakeArray runaway{ 8, 4'096, true, 0 };
	CHECK(read_growing_array(chased, MORE_DATA, 3, runaway) == MORE_DATA);
	CHECK(runaway.buffer_calls == 2); // the first call had no buffer
}

namespace {

/// The index of the one adapter of `adapters` the engine names `engine`, as DXGI's are walked, or nothing.
std::optional<std::size_t> adapter_named(std::initializer_list<std::wstring_view> adapters, std::wstring_view engine) {
	OnlyMatch<std::size_t> match;
	std::size_t index = 0;
	for (const std::wstring_view adapter : adapters) {
		if (same_adapter_name(adapter, engine)) {
			match.match(index);
		}
		++index;
	}
	return match.chosen();
}

} // namespace

TEST_CASE("the engine's adapter is the one of its name, and none where two share it") {
	CHECK(adapter_named({ L"Intel(R) UHD Graphics 770", L"NVIDIA GeForce RTX 4070", L"Microsoft Basic Render Driver" },
				  L"NVIDIA GeForce RTX 4070") == std::size_t{ 1 });
	// Two cards of one model: the engine's name cannot tell which it renders with.
	CHECK_FALSE(adapter_named({ L"NVIDIA GeForce RTX 4070", L"NVIDIA GeForce RTX 4070" }, L"NVIDIA GeForce RTX 4070")
						.has_value());
	CHECK_FALSE(adapter_named({ L"AMD Radeon RX 7800 XT" }, L"NVIDIA GeForce RTX 4070").has_value());
	OnlyMatch<int> none;
	CHECK(none.matches() == 0);
	CHECK_FALSE(none.chosen().has_value());
}
