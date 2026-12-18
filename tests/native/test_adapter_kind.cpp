// Pins the `gpu_integrated` figure's map from the renderer's adapter kind. The regressions each catches: an integrated
// GPU not read as 1, a discrete, virtual or software adapter read as anything but 0, and an adapter the renderer does
// not name (other, or a kind no version has, as a headless run reports) read as a measurement rather than unmeasured.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>

#include "core/logic/adapter_kind.h"

using gubbins::logic::AdapterKind;
using gubbins::logic::integrated_gpu_figure;

namespace {

double figure_of(AdapterKind kind) {
	return integrated_gpu_figure(static_cast<std::int32_t>(kind));
}

} // namespace

TEST_CASE("an integrated GPU is 1") {
	CHECK(figure_of(AdapterKind::INTEGRATED_GPU) == 1.0);
}

TEST_CASE("a discrete, virtual or software adapter is 0") {
	CHECK(figure_of(AdapterKind::DISCRETE_GPU) == 0.0);
	CHECK(figure_of(AdapterKind::VIRTUAL_GPU) == 0.0);
	CHECK(figure_of(AdapterKind::CPU) == 0.0);
}

TEST_CASE("an adapter the renderer does not name is unmeasured") {
	CHECK(std::isnan(figure_of(AdapterKind::OTHER)));
	CHECK(std::isnan(integrated_gpu_figure(5)));
	CHECK(std::isnan(integrated_gpu_figure(-1)));
}
