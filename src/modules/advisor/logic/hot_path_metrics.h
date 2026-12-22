#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "modules/advisor/logic/kernel_check.h"
#include "modules/advisor/logic/static_read.h"
#include "modules/diagnose/logic/trigger_program.h"

namespace gubbins::advisor {

/// What is measured of a hot path, each a metric `hot.<name>` (`hot_figure_name`). Any of them is NAN while it is not
/// measured.
enum class HotFigure : std::uint8_t {
	MS, ///< Its own time a frame on the main thread, in milliseconds: less that of the scopes nested in it.
	CALLS, ///< Its calls a frame.
	UNSEEN, ///< The percentage of its calls made for an object out of sight.
	UNCHANGED, ///< The percentage of its calls that ended with the result they had before.
	ELEMENTS, ///< The elements a call works on.
	SCALING, ///< How its time grows with its elements: 1 in line with them, 2 with their square.
	SHARE_OF_PROCESS, ///< Its time as a percentage of the step it runs in: the process step's, or the physics step's.
	COUNT,
};

inline constexpr std::size_t HOT_FIGURE_COUNT = static_cast<std::size_t>(HotFigure::COUNT);

/// The figure's name as a metric: `hot.unseen`.
std::string_view hot_figure_name(HotFigure figure);

/// What names the figure of a cost scope after `scope.<name>` in the figure catalogue (`.own` for its time), or nothing
/// for one that no scope figure gives (`SHARE_OF_PROCESS`).
std::optional<std::string_view> scope_figure_suffix(HotFigure figure);

/// The prefix of the metrics of what is proven.
inline constexpr std::string_view PROOF_PREFIX = "proof.";
/// The name of the metric that says that the hot path is proven to be `kernel`: `proof.worker`. It is 1, or not measured
/// where nothing proves it. It is never 0, so that no rule can rest on a missing proof.
std::string_view proof_name(Kernel kernel);

/// The metric of a calibration's ratio, for the rule being judged: how many times faster its target ran than GDScript.
inline constexpr std::string_view CALIBRATION_RATIO = "calibration.ratio";
/// The prefix of the metrics of the host's budgets: `budget.process_ms`.
inline constexpr std::string_view BUDGET_PREFIX = "budget.";

/// `value` written as the metric `id` is shown ("2.00 ms", "90.0 %", "1,200"), or empty where it is not measured.
std::string metric_text(std::string_view id, double value);

/// The one vocabulary of a rewrite rule's expressions and texts, and the slot of each metric in the values a rule is
/// judged over: every `hot.*` figure, every `static.*` mark, every `proof.*`, `calibration.ratio`, and the budgets that the rules name.
class HotPathMetrics : public diagnose::MetricResolver {
public:
	/// The slot of the metric `id`, a budget given one the first time a rule names it; nothing for an id no one knows.
	std::optional<std::uint32_t> resolve(std::string_view id) override;
	/// The slot of the metric `id` where it has one, giving none.
	std::optional<std::uint32_t> find(std::string_view id) const;

	static constexpr std::uint32_t slot_of(HotFigure figure) { return static_cast<std::uint32_t>(figure); }
	static constexpr std::uint32_t slot_of(Mark mark) {
		return static_cast<std::uint32_t>(HOT_FIGURE_COUNT) + static_cast<std::uint32_t>(mark);
	}
	static constexpr std::uint32_t slot_of(Kernel kernel) {
		return static_cast<std::uint32_t>(HOT_FIGURE_COUNT + MARK_COUNT) + static_cast<std::uint32_t>(kernel);
	}
	static constexpr std::uint32_t CALIBRATION_SLOT =
			static_cast<std::uint32_t>(HOT_FIGURE_COUNT + MARK_COUNT + KERNEL_COUNT);
	/// Whether the metric in `slot` is a proof.
	static constexpr bool is_proof(std::uint32_t slot) {
		return slot >= slot_of(Kernel{}) && slot < CALIBRATION_SLOT;
	}

	std::size_t slot_count() const { return CALIBRATION_SLOT + 1 + budgets_.size(); }
	/// The name of the metric in `slot`, which is below `slot_count`.
	std::string_view name_of(std::uint32_t slot) const;
	/// The budgets the rules name (`budget.process_ms`), in their slots' order from `first_budget_slot`.
	std::span<const std::string> budgets() const { return budgets_; }
	static constexpr std::uint32_t first_budget_slot() { return CALIBRATION_SLOT + 1; }

	/// One value a slot, none of them measured.
	std::vector<double> unmeasured() const;
	/// Writes the static read's `marks` into `values`.
	static void put(const Marks &marks, std::span<double> values);
	/// Writes what is proven into `values`, and leaves the rest as not measured.
	static void put(const KernelProof &proof, std::span<double> values);

	/// Forgets every budget named.
	void clear() { budgets_.clear(); }

private:
	std::vector<std::string> budgets_;
};

} // namespace gubbins::advisor
