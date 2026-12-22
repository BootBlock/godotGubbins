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
		{ "hot.elements_a_frame", std::nullopt, ValueUnit::COUNT, 0 },
		{ "hot.scaling", ".scaling", ValueUnit::NONE, 2 },
		{ "hot.share_of_process", std::nullopt, ValueUnit::PERCENT, 1 },
} };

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

void HotPathMetrics::derive(std::span<double> values) {
	double &a_frame = values[slot_of(HotFigure::ELEMENTS_A_FRAME)];
	if (!std::isnan(a_frame)) {
		return;
	}
	const double calls = values[slot_of(HotFigure::CALLS)];
	const double elements = values[slot_of(HotFigure::ELEMENTS)];
	if (std::isnan(elements)) {
		// A loop may run over any number of elements, and so may a function that calls itself and code that was not read. A
		// mark not counted is none of them.
		if (values[slot_of(Mark::LOOPS)] == 0.0 && values[slot_of(Mark::RECURSIVE_FUNCTIONS)] == 0.0 &&
				values[slot_of(Mark::UNREAD_CALLS)] == 0.0) {
			a_frame = calls;
		}
	} else {
		// A path that runs less than once a frame still has all its elements to work on when it does.
		a_frame = std::isnan(calls) ? elements : elements * std::max(calls, 1.0);
	}
}

} // namespace gubbins::advisor
