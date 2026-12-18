#include "modules/capture/capture_counters.h"

#include <limits>

#include "core/gubbins_host.h"

namespace gubbins {

namespace {

/// The indexes of the ids that start with `COMPILES_PREFIX`, worked out once.
constexpr auto COMPILE_INDEXES = [] {
	constexpr std::size_t count = [] {
		std::size_t found = 0;
		for (const std::string_view id : CaptureCounters::IDS) {
			found += id.starts_with(CaptureCounters::COMPILES_PREFIX) ? 1 : 0;
		}
		return found;
	}();
	std::array<std::size_t, count> indexes{};
	std::size_t next = 0;
	for (std::size_t index = 0; index < CaptureCounters::IDS.size(); ++index) {
		if (CaptureCounters::IDS[index].starts_with(CaptureCounters::COMPILES_PREFIX)) {
			indexes[next++] = index;
		}
	}
	return indexes;
}();

} // namespace

void CaptureCounters::hold() {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	figures_.clear();
	hold_.begin();
	for (const std::string_view id : IDS) {
		figures_.push_back(resolve_figure(id, *host.ptr()));
		if (figures_.back().has_value()) {
			hold_.need(*figures_.back(), *host.ptr());
		}
	}
	hold_.hold(main_viewport());
}

void CaptureCounters::release() {
	hold_.release();
}

std::span<const double> CaptureCounters::read() {
	const FigureContext context = hold_.context();
	for (std::size_t index = 0; index < figures_.size(); ++index) {
		const std::optional<Figure> &counter = figures_[index];
		values_[index] = counter.has_value() ? read_figure(*counter, context) : std::numeric_limits<double>::quiet_NaN();
	}
	return values_;
}

std::span<const std::size_t> CaptureCounters::compiles() {
	return COMPILE_INDEXES;
}

} // namespace gubbins
