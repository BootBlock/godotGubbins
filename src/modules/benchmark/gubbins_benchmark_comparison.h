#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/benchmark/gubbins_benchmark_report.h"

namespace gubbins {

/// A before-and-after report: each figure of two sets of runs, its change with a 95 % interval, and whether the change
/// is beyond the noise of the runs.
///
/// `with_baseline` compares a report with a baseline of the same benchmark, condition by condition; `of_conditions`
/// compares the conditions of one report with one of them (each system off in turn, or level against level). The frame
/// is judged by its mean, median, 95th and 99th percentiles and 1 % and 0.1 % lows, every other figure by its median,
/// and all of them together are corrected for their count.
class GubbinsBenchmarkComparison : public godot::RefCounted {
	GDCLASS(GubbinsBenchmarkComparison, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// Compares `report` with `baseline`. What they ran under is compared first (the machine, the renderer, the
	/// settings, the options, the benchmark's version): where anything differs that `allowed` does not name, as
	/// `settings.window_width`, the condition has no result. `figures` are the ids compared, every one where empty.
	static godot::Ref<GubbinsBenchmarkComparison> with_baseline(const godot::Ref<GubbinsBenchmarkReport> &baseline,
			const godot::Ref<GubbinsBenchmarkReport> &report, const godot::PackedStringArray &allowed,
			const godot::PackedStringArray &figures);
	/// Compares each other condition of `report` with its condition `base`, round by round.
	static godot::Ref<GubbinsBenchmarkComparison> of_conditions(const godot::Ref<GubbinsBenchmarkReport> &report,
			const godot::String &base, const godot::PackedStringArray &figures);

	/// Each pair of conditions compared: `condition`, `base` (the condition it is compared with), `mismatches` (`key`,
	/// `before`, `after`, `allowed`) and `changes` (`figure`, `statistic`, `unit`, `higher_is_worse`, `before`, `after`,
	/// `change`, `low`, `high`, `percent`, `p`, `verdict` ("lower", "higher", "no_change" or "no_result"), `reason`,
	/// `reason_text`).
	godot::Array get_comparisons() const { return data_["comparisons"]; }
	/// Whether a figure is higher, be it a gain or a loss.
	bool has_higher() const { return has_verdict("higher"); }
	/// Whether a figure is worse, for a script that must fail when a change costs more: higher, or lower for a figure such
	/// as a frame rate.
	bool has_worse() const;
	/// The rounds that conditions compared round by round need, so that a change in one of as many figures as this
	/// compares can stand the correction for their count: 6 to 30.
	int64_t get_rounds_needed() const;
	/// 1 where a figure is worse, else 2 where one has no result, else 0.
	int64_t get_exit_code() const;

	godot::Dictionary to_dictionary() const { return data_.duplicate(true); }
	godot::String to_json() const;
	/// A short table for each pair: the figures that changed or have no result, and how many did not change. With `all`,
	/// every figure.
	godot::String to_markdown(bool all) const;
	/// Writes the JSON to `path`.
	godot::Error save(const godot::String &path) const;

private:
	/// Two conditions to compare, and why they cannot be, or an empty reason.
	struct Pair {
		godot::Ref<GubbinsBenchmarkReport> before;
		godot::String before_condition;
		godot::Ref<GubbinsBenchmarkReport> after;
		godot::String after_condition;
		godot::Array mismatches;
		std::string reason;
	};

	static godot::Ref<GubbinsBenchmarkComparison> make(
			const std::vector<Pair> &pairs, bool paired, const godot::PackedStringArray &figures);
	bool has_verdict(const godot::String &verdict) const;

	godot::Dictionary data_;
};

} // namespace gubbins
