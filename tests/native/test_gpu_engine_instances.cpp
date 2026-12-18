// Pins the reading of Windows' GPU Engine instances, as Task Manager counts a GPU's load. The regressions each
// catches: an instance's name misread (its LUID's parts swapped, a decimal LUID, a field past 32 bits accepted); the
// processes using one engine not summed, or engines summed together rather than the busiest taken; another adapter's
// engines counted; a malformed name counted as an engine; no instance of the adapter read as 0 % rather than unknown;
// a load past 100 % unclamped; and the engine's adapter matched by a different name, or any adapter matched by an
// empty one.
#include <doctest/doctest.h>

#include <cmath>
#include <optional>

#include "modules/counters/logic/gpu_engines.h"

using gubbins::counters::AdapterLuid;
using gubbins::counters::GpuEngineInstance;
using gubbins::counters::GpuEngineLoad;
using gubbins::counters::parse_gpu_engine_instance;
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
	load.begin(OURS);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 30.0);
	load.add(L"pid_11_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 25.0);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_1_engtype_Copy", 40.0);
	load.add(L"pid_12_luid_0x0_0xD1F3_phys_1_eng_0_engtype_3D", 50.0); // another physical adapter's engine 0
	CHECK(load.matched() == 4);
	CHECK(load.busiest() == doctest::Approx(55.0));
}

TEST_CASE("another adapter's engines and malformed names are ignored") {
	GpuEngineLoad load;
	load.begin(OURS);
	load.add(L"pid_10_luid_0x0_0xA001_phys_0_eng_0_engtype_3D", 90.0);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 20.0);
	load.add(L"not an engine", 100.0);
	CHECK(load.matched() == 1);
	CHECK(load.malformed() == 1);
	CHECK(load.busiest() == doctest::Approx(20.0));
	load.begin(THEIRS);
	load.add(L"pid_10_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 20.0);
	CHECK(std::isnan(load.busiest())); // no instance of the adapter: unknown, never 0 %
}

TEST_CASE("a reading starts afresh, a load is clamped and a negative or unknown value counts as idle") {
	GpuEngineLoad load;
	load.begin(OURS);
	load.add(L"pid_1_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 80.0);
	load.add(L"pid_2_luid_0x0_0xD1F3_phys_0_eng_0_engtype_3D", 70.0);
	CHECK(load.busiest() == doctest::Approx(100.0));
	load.begin(OURS);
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
