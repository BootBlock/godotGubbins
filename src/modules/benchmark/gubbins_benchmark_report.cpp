#include "modules/benchmark/gubbins_benchmark_report.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/gubbins_host.h"
#include "core/project_setting.h"
#include "core/text.h"
#include "core/variant_number.h"
#include "modules/benchmark/benchmark_report_form.h"
#include "modules/benchmark/benchmark_settings.h"

namespace gubbins {

namespace {

const char *const BASELINE_EXTENSION = ".json";

/// The parts of a run that say where and how it ran, which every run of one condition must share.
constexpr std::array<const char *, 6> WHERE_PARTS{ "options", "engine_arguments", "environment", "machine", "settings",
	"host_settings" };

/// `value` as JSON gives it back, so that a run just made and one read from a file compare alike.
godot::Variant as_json(const godot::Variant &value) {
	return godot::JSON::parse_string(godot::JSON::stringify(value));
}

/// The family of the figure `id`: what comes before its first full stop.
godot::String family_of(const godot::String &id) {
	return id.get_slice(".", 0);
}

/// Whether a figure of `family` is a piece of work, which costs a run nothing where it does not run.
bool is_work(const godot::String &family) {
	return family == "scope" || family == "gpu_pass" || family == "gpu_renderer_pass";
}

} // namespace

void GubbinsBenchmarkReport::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	const godot::StringName type = get_class_static();
	ClassDB::bind_static_method(type, D_METHOD("make", "benchmark", "conditions"), &GubbinsBenchmarkReport::make,
			DEFVAL(godot::PackedStringArray()));
	ClassDB::bind_static_method(type, D_METHOD("load", "path"), &GubbinsBenchmarkReport::load);
	ClassDB::bind_static_method(type, D_METHOD("load_baseline", "name"), &GubbinsBenchmarkReport::load_baseline);
	ClassDB::bind_static_method(type, D_METHOD("get_baselines"), &GubbinsBenchmarkReport::get_baselines);
	ClassDB::bind_static_method(type, D_METHOD("get_baseline_path", "name"), &GubbinsBenchmarkReport::get_baseline_path);
	ClassDB::bind_method(D_METHOD("add_run", "run", "round"), &GubbinsBenchmarkReport::add_run, DEFVAL(1));
	ClassDB::bind_method(D_METHOD("set_commit", "commit"), &GubbinsBenchmarkReport::set_commit);
	ClassDB::bind_method(D_METHOD("get_commit"), &GubbinsBenchmarkReport::get_commit);
	ClassDB::bind_method(D_METHOD("get_name"), &GubbinsBenchmarkReport::get_name);
	ClassDB::bind_method(D_METHOD("get_condition_ids"), &GubbinsBenchmarkReport::get_condition_ids);
	ClassDB::bind_method(D_METHOD("get_run_count", "condition"), &GubbinsBenchmarkReport::get_run_count);
	ClassDB::bind_method(D_METHOD("get_messages", "condition"), &GubbinsBenchmarkReport::get_messages);
	ClassDB::bind_method(D_METHOD("has_failed_work", "condition"), &GubbinsBenchmarkReport::has_failed_work);
	ClassDB::bind_method(D_METHOD("get_limits"), &GubbinsBenchmarkReport::get_limits);
	ClassDB::bind_method(D_METHOD("get_verdict"), &GubbinsBenchmarkReport::get_verdict);
	ClassDB::bind_method(D_METHOD("get_exit_code"), &GubbinsBenchmarkReport::get_exit_code);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &GubbinsBenchmarkReport::to_dictionary);
	ClassDB::bind_method(D_METHOD("to_json"), &GubbinsBenchmarkReport::to_json);
	ClassDB::bind_method(D_METHOD("to_markdown"), &GubbinsBenchmarkReport::to_markdown);
	ClassDB::bind_method(D_METHOD("save", "path"), &GubbinsBenchmarkReport::save);
	ClassDB::bind_method(D_METHOD("save_baseline", "name"), &GubbinsBenchmarkReport::save_baseline);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "commit"), "set_commit", "get_commit");
}

godot::Ref<GubbinsBenchmarkReport> GubbinsBenchmarkReport::make(
		const godot::Ref<GubbinsBenchmark> &benchmark, const godot::PackedStringArray &conditions) {
	ERR_FAIL_COND_V_MSG(benchmark.is_null(), {}, "GubbinsBenchmarkReport: make needs a benchmark.");
	const godot::PackedStringArray problems = benchmark->get_problems();
	ERR_FAIL_COND_V_MSG(!problems.is_empty(), {}, "GubbinsBenchmarkReport: " + godot::String(" ").join(problems));
	const godot::PackedStringArray known = benchmark->get_condition_ids();
	for (const godot::String &condition : conditions) {
		ERR_FAIL_COND_V_MSG(!known.has(condition), {},
				godot::vformat("GubbinsBenchmarkReport: the benchmark has no condition %s.", condition));
	}
	godot::Ref<GubbinsBenchmarkReport> report;
	report.instantiate();
	godot::Dictionary data;
	data["format"] = benchmark_form::REPORT_FORMAT;
	data["version"] = benchmark_form::VERSION;
	data["name"] = godot::String();
	data["commit"] = godot::String();
	data["benchmark"] = benchmark->to_dictionary();
	data["resource"] = benchmark->get_path();
	godot::Array asked;
	const godot::TypedArray<GubbinsBenchmarkLimit> limits = benchmark->get_limits();
	for (int64_t index = 0; index < limits.size(); ++index) {
		const godot::Ref<GubbinsBenchmarkLimit> limit = limits[index];
		const godot::PackedStringArray held = limit->get_conditions();
		for (const godot::String &condition : held.is_empty() ? known : held) {
			if (!conditions.is_empty() && !conditions.has(condition)) {
				continue;
			}
			godot::Dictionary entry;
			entry["figure"] = limit->get_figure();
			entry["statistic"] =
					string_of(benchmark::RUN_STATISTIC_NAMES[static_cast<std::size_t>(limit->get_statistic())]);
			entry["maximum"] = limit->get_maximum();
			entry["condition"] = condition;
			asked.push_back(entry);
		}
	}
	data["asked"] = asked;
	data["where"] = godot::Dictionary();
	data["runs"] = godot::Array();
	report->data_ = as_json(data);
	return report;
}

godot::Ref<GubbinsBenchmarkReport> GubbinsBenchmarkReport::load(const godot::String &path) {
	const godot::String text = godot::FileAccess::get_file_as_string(path);
	ERR_FAIL_COND_V_MSG(text.is_empty(), {}, "GubbinsBenchmarkReport: " + path + " could not be read, or is empty.");
	const godot::Variant parsed = godot::JSON::parse_string(text);
	ERR_FAIL_COND_V_MSG(parsed.get_type() != godot::Variant::DICTIONARY, {},
			"GubbinsBenchmarkReport: " + path + " is not JSON of a report.");
	const godot::Dictionary data = parsed;
	const bool is_report = data.get("format", godot::Variant()) == godot::Variant(benchmark_form::REPORT_FORMAT);
	ERR_FAIL_COND_V_MSG(is_report && number_or_nan(data.get("version", godot::Variant())) != benchmark_form::VERSION, {},
			"GubbinsBenchmarkReport: " + path + " was made by another version of godotGubbins, which measured in another way. Make it again.");
	const bool ours = is_report &&
			data.get("runs", godot::Variant()).get_type() == godot::Variant::ARRAY &&
			data.get("asked", godot::Variant()).get_type() == godot::Variant::ARRAY &&
			data.get("where", godot::Variant()).get_type() == godot::Variant::DICTIONARY &&
			data.get("benchmark", godot::Variant()).get_type() == godot::Variant::DICTIONARY;
	ERR_FAIL_COND_V_MSG(!ours, {}, "GubbinsBenchmarkReport: " + path + " is not a report.");
	godot::Ref<GubbinsBenchmarkReport> report;
	report.instantiate();
	report->data_ = data;
	return report;
}

godot::String GubbinsBenchmarkReport::get_baseline_path(const godot::String &name) {
	return name.is_valid_filename() ?
			read_setting<godot::String>(BASELINES_SETTING, DEFAULT_BASELINES).path_join(name + godot::String(BASELINE_EXTENSION)) :
			godot::String();
}

godot::Ref<GubbinsBenchmarkReport> GubbinsBenchmarkReport::load_baseline(const godot::String &name) {
	const godot::String path = get_baseline_path(name);
	return !path.is_empty() && godot::FileAccess::file_exists(path) ? load(path) : godot::Ref<GubbinsBenchmarkReport>();
}

std::vector<BaselineNote> GubbinsBenchmarkReport::read_baselines() {
	std::vector<BaselineNote> notes;
	for (const godot::String &name : get_baselines()) {
		const godot::Ref<GubbinsBenchmarkReport> baseline = load_baseline(name);
		if (baseline.is_valid()) {
			notes.push_back({ name, baseline->benchmark_fields().get("scene", godot::String()),
					baseline->data_.get("resource", godot::String()) });
		}
	}
	return notes;
}

godot::PackedStringArray GubbinsBenchmarkReport::get_baselines() {
	godot::PackedStringArray names;
	const godot::String folder = read_setting<godot::String>(BASELINES_SETTING, DEFAULT_BASELINES);
	if (godot::DirAccess::dir_exists_absolute(folder)) {
		for (const godot::String &file : godot::DirAccess::get_files_at(folder)) {
			if (file.ends_with(BASELINE_EXTENSION)) {
				names.push_back(file.trim_suffix(BASELINE_EXTENSION));
			}
		}
	}
	names.sort();
	return names;
}

bool GubbinsBenchmarkReport::add_run(const godot::Dictionary &run, int64_t round) {
	const godot::Dictionary given = as_json(run);
	ERR_FAIL_COND_V_MSG(given.get("format", godot::Variant()) != godot::Variant(benchmark_form::RUN_FORMAT) ||
					number_or_nan(given.get("version", godot::Variant())) != benchmark_form::VERSION,
			false, "GubbinsBenchmarkReport: add_run takes the run that GubbinsBenchmarkRun gives.");
	ERR_FAIL_COND_V_MSG(
			godot::JSON::stringify(given["benchmark"]) != godot::JSON::stringify(data_.get("benchmark", godot::Variant())),
			false, "GubbinsBenchmarkReport: the run is of another benchmark, or of another version of it.");
	const godot::String condition = given["condition"];
	const std::vector<int64_t> rounds = rounds_of(condition);
	ERR_FAIL_COND_V_MSG(std::find(rounds.begin(), rounds.end(), round) != rounds.end(), false,
			godot::vformat("GubbinsBenchmarkReport: round %d has a run of %s already.", round, condition));
	ERR_FAIL_COND_V_MSG(rounds.size() >= benchmark::MAX_RUNS, false,
			godot::vformat("GubbinsBenchmarkReport: a condition has %d runs at most.",
					static_cast<int64_t>(benchmark::MAX_RUNS)));
	godot::Dictionary where;
	for (const char *part : WHERE_PARTS) {
		where[part] = benchmark_form::redacted(given[part], redactor(), part);
	}
	godot::Dictionary places = data_["where"];
	if (!places.has(condition)) {
		where["runs_differ"] = false;
		places[condition] = where;
	} else {
		godot::Dictionary first = places[condition];
		for (const char *part : WHERE_PARTS) {
			if (godot::JSON::stringify(first[part]) != godot::JSON::stringify(where[part])) {
				first["runs_differ"] = true;
			}
		}
	}
	godot::Dictionary kept;
	kept["condition"] = condition;
	kept["round"] = round;
	for (const char *part : { "frames_measured", "gpu_frames_missed", "unmeasured", "figures" }) {
		kept[part] = given[part];
	}
	kept["messages"] = benchmark_form::redacted(given.get("messages", godot::Dictionary()), redactor());
	static_cast<godot::Array>(data_["runs"]).push_back(as_json(kept));
	return true;
}

godot::Array GubbinsBenchmarkReport::runs_of(const godot::String &condition) const {
	const godot::Array runs = data_.get("runs", godot::Array());
	std::vector<godot::Dictionary> found;
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary run = runs[index];
		if (run.get("condition", godot::Variant()) == godot::Variant(condition)) {
			found.push_back(run);
		}
	}
	std::sort(found.begin(), found.end(), [](const godot::Dictionary &a, const godot::Dictionary &b) {
		return number_or_nan(a["round"]) < number_or_nan(b["round"]);
	});
	godot::Array ordered;
	for (const godot::Dictionary &run : found) {
		ordered.push_back(run);
	}
	return ordered;
}

godot::Array GubbinsBenchmarkReport::get_messages(const godot::String &condition) const {
	godot::Array found;
	const godot::Array runs = runs_of(condition);
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary run = runs[index];
		const godot::Array kept =
				static_cast<godot::Dictionary>(run.get("messages", godot::Dictionary())).get("kept", godot::Array());
		for (int64_t place = 0; place < kept.size(); ++place) {
			const godot::Dictionary message = kept[place];
			godot::Dictionary same;
			for (int64_t known = 0; known < found.size() && same.is_empty(); ++known) {
				const godot::Dictionary other = found[known];
				if (other["kind"] == message["kind"] && other["text"] == message["text"] && other["file"] == message["file"] &&
						other["line"] == message["line"] && other["function"] == message["function"]) {
					same = other;
				}
			}
			if (same.is_empty()) {
				same = message.duplicate();
				same["runs"] = 1;
				found.push_back(same);
			} else {
				same["runs"] = static_cast<int64_t>(same["runs"]) + 1;
				same["times"] = static_cast<int64_t>(same["times"]) + static_cast<int64_t>(message["times"]);
				if (same["frame"].get_type() == godot::Variant::NIL) {
					same["frame"] = message["frame"];
				}
			}
		}
	}
	return found;
}

bool GubbinsBenchmarkReport::has_failed_work(const godot::String &condition) const {
	const godot::Array runs = runs_of(condition);
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary run = runs[index];
		if (static_cast<bool>(static_cast<godot::Dictionary>(run.get("messages", godot::Dictionary())).get("work_failed", false))) {
			return true;
		}
	}
	return false;
}

bool GubbinsBenchmarkReport::is_paced(const godot::String &condition, const char *figure) const {
	return values_of(condition, figure, "median").reason == benchmark::REASON_PACED;
}

godot::String GubbinsBenchmarkReport::main_figure_of(std::initializer_list<Side> sides) {
	for (const char *figure : { "frame", "work" }) {
		if (std::none_of(sides.begin(), sides.end(), [&](const Side &side) { return side.report->is_paced(side.condition, figure); })) {
			return figure;
		}
	}
	return "process";
}

GubbinsRedactor &GubbinsBenchmarkReport::redactor() {
	if (redactor_.is_null()) {
		redactor_ = GubbinsRedactor::for_this_game();
	}
	return *redactor_.ptr();
}

void GubbinsBenchmarkReport::set_commit(const godot::String &commit) {
	// A whole hash reads as a secret to the redactor, which would take it out of the file; its start names it as well.
	constexpr int64_t WHOLE_HASH = 32;
	constexpr int64_t SHORT_HASH = 12;
	const bool whole = commit.length() >= WHOLE_HASH && commit.is_valid_hex_number();
	data_["commit"] = whole ? commit.left(SHORT_HASH) : redactor().redact(commit);
}

godot::PackedStringArray GubbinsBenchmarkReport::get_condition_ids() const {
	godot::PackedStringArray ids;
	const godot::Array keys = static_cast<godot::Dictionary>(data_.get("where", godot::Dictionary())).keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		ids.push_back(keys[index]);
	}
	return ids;
}

int64_t GubbinsBenchmarkReport::get_run_count(const godot::String &condition) const {
	return runs_of(condition).size();
}

std::vector<int64_t> GubbinsBenchmarkReport::rounds_of(const godot::String &condition) const {
	std::vector<int64_t> rounds;
	const godot::Array runs = runs_of(condition);
	for (int64_t index = 0; index < runs.size(); ++index) {
		rounds.push_back(static_cast<int64_t>(static_cast<godot::Dictionary>(runs[index])["round"]));
	}
	return rounds;
}

godot::Dictionary GubbinsBenchmarkReport::where_of(const godot::String &condition) const {
	return static_cast<godot::Dictionary>(data_.get("where", godot::Dictionary())).get(condition, godot::Dictionary());
}

godot::PackedStringArray GubbinsBenchmarkReport::figures_of(const godot::String &condition) const {
	godot::PackedStringArray ids;
	const godot::Array runs = runs_of(condition);
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Array keys =
				static_cast<godot::Dictionary>(static_cast<godot::Dictionary>(runs[index])["figures"]).keys();
		for (int64_t key = 0; key < keys.size(); ++key) {
			if (!ids.has(keys[key])) {
				ids.push_back(keys[key]);
			}
		}
	}
	ids.sort();
	return ids;
}

godot::Dictionary GubbinsBenchmarkReport::first_entry(const godot::String &figure) const {
	const godot::Array runs = data_.get("runs", godot::Array());
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary figures = static_cast<godot::Dictionary>(runs[index])["figures"];
		if (figures.has(figure)) {
			return figures[figure];
		}
	}
	return {};
}

godot::String GubbinsBenchmarkReport::unit_of(const godot::String &figure) const {
	return first_entry(figure).get("unit", "number");
}

bool GubbinsBenchmarkReport::is_higher_worse(const godot::String &figure) const {
	return first_entry(figure).get("higher_is_worse", true);
}

benchmark::RunValues GubbinsBenchmarkReport::values_of(
		const godot::String &condition, const godot::String &figure, const godot::String &statistic) const {
	benchmark::RunValues result;
	const godot::Array runs = runs_of(condition);
	if (runs.is_empty()) {
		result.reason = "no_condition";
		return result;
	}
	if (static_cast<bool>(where_of(condition).get("runs_differ", false))) {
		result.reason = "runs_differ";
		return result;
	}
	if (has_failed_work(condition)) {
		result.reason = benchmark::REASON_WORK_FAILED;
		return result;
	}
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary run = runs[index];
		const godot::Dictionary figures = run["figures"];
		const godot::Dictionary entry = figures.get(figure, godot::Dictionary());
		const godot::Dictionary unmeasured = run.get("unmeasured", godot::Dictionary());
		godot::Variant reason = entry.get("reason", godot::Variant());
		if (entry.is_empty()) {
			const godot::String family = family_of(figure);
			if (!unmeasured.has(family) && is_work(family) && !first_entry(figure).is_empty()) {
				result.values.push_back(0.0);
				continue;
			}
			reason = unmeasured.get(family, string_of(benchmark::REASON_NOT_MEASURED));
		}
		if (reason.get_type() != godot::Variant::NIL) {
			result.reason = utf8_of(reason);
			result.values.clear();
			return result;
		}
		const godot::Dictionary statistics = entry.get("statistics", godot::Dictionary());
		const double value = number_or_nan(statistics.get(statistic, godot::Variant()));
		if (std::isnan(value)) {
			result.reason = benchmark::REASON_NOT_MEASURED;
			result.values.clear();
			return result;
		}
		result.values.push_back(value);
	}
	return result;
}

benchmark::LimitJudgement GubbinsBenchmarkReport::judgement_of(const godot::Dictionary &limit) const {
	return benchmark::judge_limit(
			values_of(limit["condition"], limit["figure"], limit["statistic"]), number_or_nan(limit["maximum"]));
}

godot::Array GubbinsBenchmarkReport::get_limits() const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::Array asked = data_.get("asked", godot::Array());
	godot::Array judged;
	for (int64_t index = 0; index < asked.size(); ++index) {
		godot::Dictionary limit = static_cast<godot::Dictionary>(asked[index]).duplicate();
		const benchmark::LimitJudgement judgement = judgement_of(limit);
		limit["unit"] = unit_of(limit["figure"]);
		limit["verdict"] = benchmark_form::name_of(judgement.verdict);
		benchmark_form::write_reason(limit, *host.ptr(), string_of(judgement.reason));
		benchmark_form::write_interval(limit, judgement.interval);
		judged.push_back(limit);
	}
	return judged;
}

benchmark::Verdict GubbinsBenchmarkReport::verdict() const {
	if (static_cast<godot::Array>(data_.get("runs", godot::Array())).is_empty()) {
		return benchmark::Verdict::NO_RESULT;
	}
	std::vector<benchmark::Verdict> verdicts;
	const godot::Array asked = data_.get("asked", godot::Array());
	for (int64_t index = 0; index < asked.size(); ++index) {
		verdicts.push_back(judgement_of(asked[index]).verdict);
	}
	for (const godot::String &condition : get_condition_ids()) {
		if (has_failed_work(condition)) {
			verdicts.push_back(benchmark::Verdict::NO_RESULT);
		}
	}
	return benchmark::worst_of(verdicts);
}

godot::String GubbinsBenchmarkReport::get_verdict() const {
	return benchmark_form::name_of(verdict());
}

int64_t GubbinsBenchmarkReport::get_exit_code() const {
	return benchmark_form::exit_code_of(verdict());
}

godot::Dictionary GubbinsBenchmarkReport::to_dictionary() const {
	godot::Dictionary report = data_.duplicate(true);
	report["limits"] = get_limits();
	report["verdict"] = get_verdict();
	report["exit_code"] = get_exit_code();
	return report;
}

godot::String GubbinsBenchmarkReport::to_json() const {
	// On one line: a line for each sample of each figure would be most of the file.
	return godot::JSON::stringify(to_dictionary(), "", false);
}

godot::String GubbinsBenchmarkReport::to_markdown() const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::Dictionary fields = benchmark_fields();
	const godot::Array limits = get_limits();
	const godot::String verdict = get_verdict();
	godot::String text = "**" + benchmark_form::table_text(fields.get("id", godot::String())) + "**: " +
			host->translate(limits.is_empty() && verdict == "pass" ? godot::String("no limits set") : verdict) + "\n\n";
	if (limits.is_empty()) {
		text += "| " + host->translate("Condition") + " | " + host->translate("Runs") + " | " +
				host->translate("Figure") + " | " + host->translate("Median") + " | " + host->translate("99th percentile") +
				" |\n|---|---:|---|---:|---:|\n";
		for (const godot::String &condition : get_condition_ids()) {
			const godot::String figure = main_figure_of({ { this, condition } });
			text += "| " + benchmark_form::table_text(condition) + " | " +
					godot::String::num_int64(get_run_count(condition)) + " | `" + figure + "`";
			for (const char *statistic : { "median", "p99" }) {
				const benchmark::RunValues runs = values_of(condition, figure, statistic);
				text += " | " +
						(runs.reason.empty() ? benchmark_form::value_in("ms", benchmark::median_of(runs.values)) :
											   godot::String("-"));
			}
			text += " |\n";
		}
		return text + unmeasured_note() + messages_note();
	}
	text += "| " + host->translate("Condition") + " | " + host->translate("Figure") + " | " +
			host->translate("Measured") + " | " + host->translate("95 % interval") + " | " + host->translate("Limit") +
			" | " + host->translate("Verdict") + " |\n|---|---|---:|---:|---:|---|\n";
	for (int64_t index = 0; index < limits.size(); ++index) {
		const godot::Dictionary limit = limits[index];
		const godot::String unit = limit["unit"];
		const bool bounded = limit["low"].get_type() != godot::Variant::NIL;
		const godot::String why = limit["reason_text"].get_type() == godot::Variant::NIL ?
				godot::String() :
				": " + godot::String(limit["reason_text"]);
		text += "| " + benchmark_form::table_text(limit["condition"]) + " | `" +
				benchmark_form::table_text(limit["figure"]) + "` " + godot::String(limit["statistic"]) + " | " +
				benchmark_form::cell(limit, "estimate", unit) + " | " +
				(bounded ? benchmark_form::cell(limit, "low", unit) + " to " + benchmark_form::cell(limit, "high", unit) :
						   godot::String("-")) +
				" | " + benchmark_form::cell(limit, "maximum", unit) + " | " +
				host->translate(godot::String(limit["verdict"])) + benchmark_form::table_text(why) + " |\n";
	}
	return text + unmeasured_note() + messages_note();
}

godot::String GubbinsBenchmarkReport::messages_note() const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	godot::String note;
	for (const godot::String &condition : get_condition_ids()) {
		const godot::Array messages = get_messages(condition);
		for (int64_t index = 0; index < messages.size(); ++index) {
			const godot::Dictionary message = messages[index];
			const bool measured = message["frame"].get_type() != godot::Variant::NIL;
			note += "- " + benchmark_form::table_text(condition) + ": " + benchmark_form::message_text(message) + " (" +
					host->translate_filled(measured ? "{runs} of {all} runs, first in measured frame {frame}" : "{runs} of {all} runs, in no measured frame",
							{ { "runs", message["runs"] }, { "all", get_run_count(condition) },
									{ "frame", measured ? static_cast<int64_t>(message["frame"]) : 0 } }) +
					")\n";
		}
		int64_t not_kept = 0;
		const godot::Array runs = runs_of(condition);
		for (int64_t index = 0; index < runs.size(); ++index) {
			const godot::Dictionary run = runs[index];
			not_kept += static_cast<int64_t>(static_cast<godot::Dictionary>(run.get("messages", godot::Dictionary())).get("not_kept", 0));
		}
		if (not_kept > 0) {
			note += "- " + benchmark_form::table_text(condition) + ": " +
					host->translate_filled("{count} more messages, which the report does not keep", { { "count", not_kept } }) + "\n";
		}
	}
	return note.is_empty() ? note : "\n" + host->translate("Errors and warnings of the game") + ":\n\n" + note;
}

godot::String GubbinsBenchmarkReport::unmeasured_note() const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::Array runs = data_.get("runs", godot::Array());
	godot::Dictionary reasons;
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary figures = static_cast<godot::Dictionary>(runs[index])["figures"];
		const godot::Array ids = figures.keys();
		for (int64_t entry = 0; entry < ids.size(); ++entry) {
			const godot::Variant reason = static_cast<godot::Dictionary>(figures[ids[entry]]).get("reason", godot::Variant());
			if (reason.get_type() != godot::Variant::NIL && !reasons.has(ids[entry])) {
				reasons[ids[entry]] = benchmark_form::reason_text(*host.ptr(), reason);
			}
		}
	}
	if (reasons.is_empty()) {
		return {};
	}
	godot::String note = "\n" + host->translate("Not measured") + ":\n\n";
	const godot::Array ids = reasons.keys();
	for (int64_t index = 0; index < ids.size(); ++index) {
		note += "- `" + benchmark_form::table_text(ids[index]) + "`: " + godot::String(reasons[ids[index]]) + "\n";
	}
	return note;
}

godot::Error GubbinsBenchmarkReport::save(const godot::String &path) const {
	return benchmark_form::write_text(path, to_json() + "\n");
}

godot::Error GubbinsBenchmarkReport::save_baseline(const godot::String &name) const {
	const godot::String path = get_baseline_path(name);
	ERR_FAIL_COND_V_MSG(path.is_empty(), godot::ERR_INVALID_PARAMETER,
			"GubbinsBenchmarkReport: a baseline needs a name that a file can have.");
	godot::Dictionary baseline = to_dictionary();
	const godot::Array runs = baseline["runs"];
	ERR_FAIL_COND_V_MSG(
			runs.is_empty(), godot::ERR_UNCONFIGURED, "GubbinsBenchmarkReport: a report with no runs is no baseline.");
	for (const godot::String &condition : get_condition_ids()) {
		ERR_FAIL_COND_V_MSG(has_failed_work(condition), godot::ERR_INVALID_DATA,
				"GubbinsBenchmarkReport: an error stopped a part of the work of " + condition + ", so the report is no baseline.");
	}
	baseline["name"] = name;
	for (int64_t index = 0; index < runs.size(); ++index) {
		const godot::Dictionary figures = static_cast<godot::Dictionary>(runs[index])["figures"];
		const godot::Array entries = figures.values();
		for (int64_t entry = 0; entry < entries.size(); ++entry) {
			static_cast<godot::Dictionary>(entries[entry]).erase("samples");
		}
	}
	// A line a value, sorted, so that a change of the baseline reads well under version control.
	return benchmark_form::write_text(path, godot::JSON::stringify(baseline, "\t", true) + "\n");
}

} // namespace gubbins
