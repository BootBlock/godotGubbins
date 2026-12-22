#include "modules/advisor/logic/hot_path_metrics.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/logic/value_format.h"

namespace gubbins::advisor {

namespace {

using logic::ValueUnit;

/// How a hot path's figure is named, found among a cost scope's figures and written.
struct HotEntry {
	std::string_view name;
	std::optional<std::string_view> suffix;
	ValueUnit unit;
	int precision;
};

/// By `HotFigure`.
constexpr std::array<HotEntry, HOT_FIGURE_COUNT> HOT_ENTRIES{ {
		{ "hot.ms", ".own", ValueUnit::MILLISECONDS, 2 },
		{ "hot.calls", ".calls", ValueUnit::NONE, 1 },
		{ "hot.unseen", ".unseen", ValueUnit::PERCENT, 1 },
		{ "hot.unchanged", ".unchanged", ValueUnit::PERCENT, 1 },
		{ "hot.elements", ".elements", ValueUnit::COUNT, 0 },
		{ "hot.scaling", ".scaling", ValueUnit::NONE, 2 },
		{ "hot.share_of_process", std::nullopt, ValueUnit::PERCENT, 1 },
} };

/// By `Kernel`.
constexpr std::array<std::string_view, KERNEL_COUNT> PROOF_NAMES{ "proof.worker", "proof.compute", "proof.vertex",
	"proof.fragment" };

struct Written {
	ValueUnit unit = ValueUnit::COUNT;
	int precision = 0;
};

Written written_as(std::string_view id) {
	for (const HotEntry &entry : HOT_ENTRIES) {
		if (entry.name == id) {
			return { entry.unit, entry.precision };
		}
	}
	if (id == CALIBRATION_RATIO) {
		return { ValueUnit::NONE, 1 };
	}
	if (id.ends_with("_share")) {
		return { ValueUnit::PERCENT, 1 };
	}
	if (id.ends_with("_ms")) {
		return { ValueUnit::MILLISECONDS, 2 };
	}
	if (id.ends_with("_bytes")) {
		return { ValueUnit::BYTES, 1 };
	}
	return {};
}

} // namespace

std::string_view hot_figure_name(HotFigure figure) {
	return HOT_ENTRIES[static_cast<std::size_t>(figure)].name;
}

std::string_view proof_name(Kernel kernel) {
	return PROOF_NAMES[static_cast<std::size_t>(kernel)];
}

std::optional<std::string_view> scope_figure_suffix(HotFigure figure) {
	return HOT_ENTRIES[static_cast<std::size_t>(figure)].suffix;
}

std::string metric_text(std::string_view id, double value) {
	const Written written = written_as(id);
	const std::int64_t key = logic::quantise(value, written.unit, written.precision);
	if (key == logic::UNAVAILABLE) {
		return {};
	}
	std::array<char, logic::MAX_FORMATTED> text{};
	const std::size_t length = logic::format(key, written.unit, written.precision, text.data(), text.size());
	return std::string(text.data(), length);
}

std::optional<std::uint32_t> HotPathMetrics::find(std::string_view id) const {
	for (std::size_t index = 0; index < HOT_FIGURE_COUNT; ++index) {
		if (HOT_ENTRIES[index].name == id) {
			return static_cast<std::uint32_t>(index);
		}
	}
	if (const std::optional<Mark> mark = mark_named(id)) {
		return slot_of(*mark);
	}
	for (std::size_t index = 0; index < KERNEL_COUNT; ++index) {
		if (PROOF_NAMES[index] == id) {
			return slot_of(static_cast<Kernel>(index));
		}
	}
	if (id == CALIBRATION_RATIO) {
		return CALIBRATION_SLOT;
	}
	for (std::size_t index = 0; index < budgets_.size(); ++index) {
		if (budgets_[index] == id) {
			return first_budget_slot() + static_cast<std::uint32_t>(index);
		}
	}
	return std::nullopt;
}

std::optional<std::uint32_t> HotPathMetrics::resolve(std::string_view id) {
	if (const std::optional<std::uint32_t> slot = find(id)) {
		return slot;
	}
	if (!id.starts_with(BUDGET_PREFIX) || id.size() == BUDGET_PREFIX.size()) {
		return std::nullopt;
	}
	budgets_.emplace_back(id);
	return first_budget_slot() + static_cast<std::uint32_t>(budgets_.size() - 1);
}

std::string_view HotPathMetrics::name_of(std::uint32_t slot) const {
	if (slot < HOT_FIGURE_COUNT) {
		return HOT_ENTRIES[slot].name;
	}
	if (is_proof(slot)) {
		return proof_name(static_cast<Kernel>(slot - slot_of(Kernel{})));
	}
	if (slot < CALIBRATION_SLOT) {
		return mark_name(static_cast<Mark>(slot - HOT_FIGURE_COUNT));
	}
	return slot == CALIBRATION_SLOT ? CALIBRATION_RATIO : std::string_view(budgets_[slot - first_budget_slot()]);
}

std::vector<double> HotPathMetrics::unmeasured() const {
	return std::vector<double>(slot_count(), std::numeric_limits<double>::quiet_NaN());
}

void HotPathMetrics::put(const Marks &marks, std::span<double> values) {
	for (std::size_t index = 0; index < MARK_COUNT; ++index) {
		const Mark mark = static_cast<Mark>(index);
		values[slot_of(mark)] = marks[mark];
	}
}

void HotPathMetrics::put(const KernelProof &proof, std::span<double> values) {
	for (std::size_t index = 0; index < KERNEL_COUNT; ++index) {
		const Kernel kernel = static_cast<Kernel>(index);
		if (proof[kernel]) {
			values[slot_of(kernel)] = 1.0;
		}
	}
}

} // namespace gubbins::advisor
