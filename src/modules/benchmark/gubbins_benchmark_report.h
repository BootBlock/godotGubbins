#pragma once

#include <initializer_list>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/baseline_list.h"
#include "core/gubbins_redactor.h"
#include "modules/benchmark/gubbins_benchmark.h"
#include "modules/benchmark/logic/judgement.h"

namespace gubbins {

/// The runs of a benchmark, the limits judged over them, and what they come to: a pass, a failure or no result, with
/// the script's exit code. A result that is not certain is never a pass.
///
/// `make` starts one for a benchmark and `add_run` gives it each run (`GubbinsBenchmarkRun.finished`); `load` reads one
/// back. Saved as a baseline (`save_baseline`) it keeps the statistics of each run and leaves the samples out.
class GubbinsBenchmarkReport : public godot::RefCounted {
	GDCLASS(GubbinsBenchmarkReport, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// An empty report of `benchmark` for runs of `conditions` (all of them where empty), with the limits that hold for
	/// those; null, with an error, for a benchmark at fault or a condition it does not have.
	static godot::Ref<GubbinsBenchmarkReport> make(
			const godot::Ref<GubbinsBenchmark> &benchmark, const godot::PackedStringArray &conditions);
	/// The report or baseline at `path`; null, with an error, where there is none or it is of another form.
	static godot::Ref<GubbinsBenchmarkReport> load(const godot::String &path);
	/// The baseline `name` of the project's folder of them (`gubbins/benchmark/baselines`); null where there is none.
	static godot::Ref<GubbinsBenchmarkReport> load_baseline(const godot::String &name);
	/// The name of each baseline in that folder, in order.
	static godot::PackedStringArray get_baselines();
	/// The path of the baseline `name`, whether or not there is one; empty for a name that no file can have.
	static godot::String get_baseline_path(const godot::String &name);

	/// Adds `run`, the texts it ran under redacted as an evidence bundle's are, as part of the round `round` (from 1): the runs of one round are compared with each other. False, with
	/// an error, for a run of another form or benchmark, and for a second run of one condition in one round.
	bool add_run(const godot::Dictionary &run, int64_t round);

	/// What the caller calls the version of the game it measured; the suite never asks for it. A whole commit hash is
	/// kept as its first 12 digits, any other text is redacted.
	void set_commit(const godot::String &commit);
	godot::String get_commit() const { return data_.get("commit", godot::String()); }
	/// The baseline's name, empty for a report that is not one.
	godot::String get_name() const { return data_.get("name", godot::String()); }
	godot::PackedStringArray get_condition_ids() const;
	/// The errors and warnings of the runs of `condition`, each different one once: `kind`, `text`, `file`, `line`,
	/// `function`, `runs` (how many had it), `times` in all of them, and `frame`, the first measured frame that had it in the
	/// first run where one did, or null.
	godot::Array get_messages(const godot::String &condition) const;
	/// Whether an error stopped a script, or a shader did not compile, in a run of `condition`. It has no result then.
	bool has_failed_work(const godot::String &condition) const;
	/// The runs of `condition`.
	int64_t get_run_count(const godot::String &condition) const;

	/// Each limit judged: `figure`, `statistic`, `maximum`, `condition`, `unit`, `verdict` ("pass", "fail" or
	/// "no_result"), `reason`, `reason_text`, and the middle of the runs with its 95 % interval (`estimate`, `low`,
	/// `high`).
	godot::Array get_limits() const;
	/// What the limits come to: "pass" (as for a report with no limits), "fail" or "no_result".
	godot::String get_verdict() const;
	/// 0 for a pass, 1 for a failure and 2 for no result.
	int64_t get_exit_code() const;

	godot::Dictionary to_dictionary() const;
	godot::String to_json() const;
	/// The limits, or with none each condition's frame, as a Markdown table.
	godot::String to_markdown() const;
	/// Writes the JSON to `path`.
	godot::Error save(const godot::String &path) const;
	/// Writes it as the baseline `name`, in place of the last of that name. An error for a report with no runs, or
	/// with a run in which work failed.
	godot::Error save_baseline(const godot::String &name) const;

	/// Native: each baseline as a prompt names it (`set_baseline_reader`).
	static std::vector<BaselineNote> read_baselines();

	/// Native: a statistic of a figure over the runs of `condition`, one value a run in the order of the rounds, or why
	/// there are none. A scope or a GPU pass that another run of the report has cost 0 in a run that it is not in.
	benchmark::RunValues values_of(
			const godot::String &condition, const godot::String &figure, const godot::String &statistic) const;
	/// Native: the rounds of `condition`, in the order of its values.
	std::vector<int64_t> rounds_of(const godot::String &condition) const;
	/// Native: the unit of `figure`, from the first run that has it.
	godot::String unit_of(const godot::String &figure) const;
	/// Native: whether a higher value of `figure` is a loss, from the first run that has it.
	bool is_higher_worse(const godot::String &figure) const;
	/// Native: every figure a run of `condition` has, in order.
	godot::PackedStringArray figures_of(const godot::String &condition) const;
	/// Native: what the runs of `condition` ran under, or an empty dictionary.
	godot::Dictionary where_of(const godot::String &condition) const;
	/// Native: whether something held the frames of `condition` back, and the pause is in `figure`.
	bool is_paced(const godot::String &condition, const char *figure) const;
	/// Native: a condition of a report.
	struct Side {
		const GubbinsBenchmarkReport *report;
		godot::String condition;
	};
	/// Native: the figure that says what a frame of each of `sides` cost: "frame", or the widest part of it that holds no
	/// pause.
	static godot::String main_figure_of(std::initializer_list<Side> sides);
	/// Native: the benchmark's own part.
	godot::Dictionary benchmark_fields() const { return data_.get("benchmark", godot::Dictionary()); }

private:
	benchmark::Verdict verdict() const;
	benchmark::LimitJudgement judgement_of(const godot::Dictionary &limit) const;
	/// `figure` of the first run that has it, or an empty dictionary.
	godot::Dictionary first_entry(const godot::String &figure) const;
	/// The figures that the runs say they could not measure, each with the reason. Empty where there is none.
	godot::String unmeasured_note() const;
	/// The errors and warnings of each condition. Empty where there is none.
	godot::String messages_note() const;
	/// The redactor of this game, made at its first use.
	GubbinsRedactor &redactor();
	/// The runs of `condition`, in the order of their rounds.
	godot::Array runs_of(const godot::String &condition) const;

	/// The report as it is written, but for what is judged from it.
	godot::Dictionary data_;
	godot::Ref<GubbinsRedactor> redactor_;
};

} // namespace gubbins
