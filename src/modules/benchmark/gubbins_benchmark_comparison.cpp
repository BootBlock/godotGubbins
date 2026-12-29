#include "modules/benchmark/gubbins_benchmark_comparison.h"

#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "core/variant_number.h"
#include "modules/benchmark/benchmark_report_form.h"

namespace gubbins {

namespace {

constexpr std::array<const char *, 6> FRAME_STATISTICS{ "mean", "median", "p95", "p99", "low_1", "low_01" };
constexpr std::array<const char *, 1> OTHER_STATISTICS{ "median" };

/// `figure` has every statistic of a frame where it is the one that says what a frame cost.
std::span<const char *const> statistics_for(const godot::String &figure, const godot::String &main_figure) {
	return figure == "frame" || figure == main_figure ? std::span<const char *const>(FRAME_STATISTICS) :
							   std::span<const char *const>(OTHER_STATISTICS);
}

/// Every single value in `value`, by its path of keys parted by full stops, added to `out`.
void flatten(const godot::String &path, const godot::Variant &value, godot::Dictionary &out) {
	if (value.get_type() != godot::Variant::DICTIONARY) {
		out[path] = value;
		return;
	}
	const godot::Dictionary fields = value;
	const godot::Array keys = fields.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		flatten(path + godot::String(".") + godot::String(keys[index]), fields[keys[index]], out);
	}
}

/// What the runs of `condition` ran under and of which benchmark, flat.
godot::Dictionary conditions_of(const GubbinsBenchmarkReport &report, const godot::String &condition) {
	godot::Dictionary flat;
	flatten("benchmark", report.benchmark_fields(), flat);
	const godot::Dictionary where = report.where_of(condition);
	const godot::Array keys = where.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		if (godot::String(keys[index]) != "runs_differ") {
			flatten(keys[index], where[keys[index]], flat);
		}
	}
	return flat;
}

/// The messages of `after` that `before` does not have. Their lines are left out: a change of the file moves them.
godot::Array new_messages(const godot::Array &before, const godot::Array &after) {
	const auto name_of = [](const godot::Dictionary &message) {
		return godot::Array::make(message["kind"], message["text"], message["file"], message["function"]);
	};
	godot::Array known_names;
	for (int64_t index = 0; index < before.size(); ++index) {
		known_names.push_back(name_of(before[index]));
	}
	godot::Array found;
	for (int64_t index = 0; index < after.size(); ++index) {
		if (!known_names.has(name_of(after[index]))) {
			found.push_back(after[index]);
		}
	}
	return found;
}

/// Each value that differs between the two sides, one that only one of them has among them.
godot::Array mismatches_of(
		const godot::Dictionary &before, const godot::Dictionary &after, const godot::PackedStringArray &allowed) {
	godot::PackedStringArray keys;
	for (const godot::Dictionary &side : { before, after }) {
		const godot::Array own = side.keys();
		for (int64_t index = 0; index < own.size(); ++index) {
			if (!keys.has(own[index])) {
				keys.push_back(own[index]);
			}
		}
	}
	keys.sort();
	godot::Array mismatches;
	for (const godot::String &key : keys) {
		const godot::Variant was = before.get(key, godot::Variant());
		const godot::Variant is = after.get(key, godot::Variant());
		if (before.has(key) != after.has(key) || godot::JSON::stringify(was) != godot::JSON::stringify(is)) {
			godot::Dictionary mismatch;
			mismatch["key"] = key;
			mismatch["before"] = was;
			mismatch["after"] = is;
			mismatch["allowed"] = allowed.has(key);
			mismatches.push_back(mismatch);
		}
	}
	return mismatches;
}

bool all_allowed(const godot::Array &mismatches) {
	for (int64_t index = 0; index < mismatches.size(); ++index) {
		if (!static_cast<bool>(static_cast<godot::Dictionary>(mismatches[index])["allowed"])) {
			return false;
		}
	}
	return true;
}

godot::Dictionary side_of(const GubbinsBenchmarkReport &report) {
	godot::Dictionary side;
	side["name"] = report.get_name();
	side["commit"] = report.get_commit();
	return side;
}

godot::Variant known(const std::optional<double> &value) {
	return value.has_value() ? godot::Variant(*value) : godot::Variant();
}

/// `text` with a plus sign where the number `key` of `fields` is above 0.
godot::String with_sign(const godot::Dictionary &fields, const char *key, const godot::String &text) {
	return number_or_nan(fields[key]) > 0.0 ? "+" + text : text;
}

} // namespace

void GubbinsBenchmarkComparison::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	const godot::StringName type = get_class_static();
	ClassDB::bind_static_method(type, D_METHOD("with_baseline", "baseline", "report", "allowed", "figures"),
			&GubbinsBenchmarkComparison::with_baseline, DEFVAL(godot::PackedStringArray()),
			DEFVAL(godot::PackedStringArray()));
	ClassDB::bind_static_method(type, D_METHOD("of_conditions", "report", "base", "figures"),
			&GubbinsBenchmarkComparison::of_conditions, DEFVAL(godot::PackedStringArray()));
	ClassDB::bind_method(D_METHOD("get_comparisons"), &GubbinsBenchmarkComparison::get_comparisons);
	ClassDB::bind_method(D_METHOD("has_higher"), &GubbinsBenchmarkComparison::has_higher);
	ClassDB::bind_method(D_METHOD("has_worse"), &GubbinsBenchmarkComparison::has_worse);
	ClassDB::bind_method(D_METHOD("get_rounds_needed"), &GubbinsBenchmarkComparison::get_rounds_needed);
	ClassDB::bind_method(D_METHOD("get_exit_code"), &GubbinsBenchmarkComparison::get_exit_code);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &GubbinsBenchmarkComparison::to_dictionary);
	ClassDB::bind_method(D_METHOD("to_json"), &GubbinsBenchmarkComparison::to_json);
	ClassDB::bind_method(D_METHOD("to_markdown", "all"), &GubbinsBenchmarkComparison::to_markdown, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("save", "path"), &GubbinsBenchmarkComparison::save);
}

godot::Ref<GubbinsBenchmarkComparison> GubbinsBenchmarkComparison::with_baseline(
		const godot::Ref<GubbinsBenchmarkReport> &baseline, const godot::Ref<GubbinsBenchmarkReport> &report,
		const godot::PackedStringArray &allowed, const godot::PackedStringArray &figures) {
	ERR_FAIL_COND_V_MSG(
			baseline.is_null() || report.is_null(), {}, "GubbinsBenchmarkComparison: with_baseline needs two reports.");
	std::vector<Pair> pairs;
	for (const godot::String &condition : report->get_condition_ids()) {
		Pair pair{ baseline, condition, report, condition, godot::Array(), {} };
		if (baseline->get_run_count(condition) == 0) {
			pair.reason = "no_condition";
		} else {
			pair.mismatches = mismatches_of(
					conditions_of(*baseline.ptr(), condition), conditions_of(*report.ptr(), condition), allowed);
			pair.reason = all_allowed(pair.mismatches) ? "" : "conditions_differ";
		}
		pairs.push_back(pair);
	}
	const godot::Ref<GubbinsBenchmarkComparison> comparison = make(pairs, false, figures);
	comparison->data_["before"] = side_of(*baseline.ptr());
	comparison->data_["after"] = side_of(*report.ptr());
	return comparison;
}

godot::Ref<GubbinsBenchmarkComparison> GubbinsBenchmarkComparison::of_conditions(
		const godot::Ref<GubbinsBenchmarkReport> &report, const godot::String &base,
		const godot::PackedStringArray &figures) {
	ERR_FAIL_COND_V_MSG(report.is_null(), {}, "GubbinsBenchmarkComparison: of_conditions needs a report.");
	ERR_FAIL_COND_V_MSG(!report->get_condition_ids().has(base), {},
			godot::vformat("GubbinsBenchmarkComparison: the report has no condition %s.", base));
	std::vector<Pair> pairs;
	for (const godot::String &condition : report->get_condition_ids()) {
		if (condition != base) {
			const bool same_rounds = report->rounds_of(base) == report->rounds_of(condition);
			pairs.push_back({ report, base, report, condition, godot::Array(), same_rounds ? "" : "rounds_differ" });
		}
	}
	const godot::Ref<GubbinsBenchmarkComparison> comparison = make(pairs, true, figures);
	comparison->data_["before"] = side_of(*report.ptr());
	comparison->data_["after"] = side_of(*report.ptr());
	return comparison;
}

godot::Ref<GubbinsBenchmarkComparison> GubbinsBenchmarkComparison::make(
		const std::vector<Pair> &pairs, bool paired, const godot::PackedStringArray &figures) {
	godot::Ref<GubbinsBenchmarkComparison> comparison;
	comparison.instantiate();
	std::vector<benchmark::Change> changes;
	std::vector<godot::Dictionary> rows;
	godot::Array compared;
	for (const Pair &pair : pairs) {
		const godot::String main_figure = GubbinsBenchmarkReport::main_figure_of({ { pair.before.ptr(), pair.before_condition },
				{ pair.after.ptr(), pair.after_condition } });
		godot::PackedStringArray ids = figures;
		if (ids.is_empty()) {
			ids = pair.before->figures_of(pair.before_condition);
			for (const godot::String &id : pair.after->figures_of(pair.after_condition)) {
				if (!ids.has(id)) {
					ids.push_back(id);
				}
			}
			ids.sort();
			for (const char *held : { "frame", "work", "draw" }) {
				if (pair.before->is_paced(pair.before_condition, held) || pair.after->is_paced(pair.after_condition, held)) {
					ids.erase(held);
				}
			}
		}
		godot::Array own_rows;
		for (const godot::String &id : ids) {
			for (const char *statistic : statistics_for(id, main_figure)) {
				benchmark::Change change;
				if (pair.reason.empty()) {
					change.before = pair.before->values_of(pair.before_condition, id, statistic);
					change.after = pair.after->values_of(pair.after_condition, id, statistic);
				} else {
					change.before.reason = pair.reason;
				}
				changes.push_back(std::move(change));
				godot::Dictionary row;
				row["figure"] = id;
				row["statistic"] = statistic;
				row["unit"] = pair.after->unit_of(id);
				row["higher_is_worse"] = pair.after->is_higher_worse(id);
				own_rows.push_back(row);
				rows.push_back(row);
			}
		}
		godot::Dictionary entry;
		entry["condition"] = pair.after_condition;
		entry["base"] = pair.before_condition;
		entry["mismatches"] = pair.mismatches;
		entry["main_figure"] = main_figure;
		const godot::Array messages_before = pair.before->get_messages(pair.before_condition);
		const godot::Array messages_after = pair.after->get_messages(pair.after_condition);
		entry["new_messages"] = new_messages(messages_before, messages_after);
		entry["gone_messages"] = new_messages(messages_after, messages_before);
		entry["changes"] = own_rows;
		compared.push_back(entry);
	}
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const std::vector<benchmark::ChangeJudgement> judged = benchmark::judge_changes(changes, paired);
	for (std::size_t index = 0; index < judged.size(); ++index) {
		const benchmark::ChangeJudgement &judgement = judged[index];
		godot::Dictionary &row = rows[index];
		row["before"] = known(judgement.before);
		row["after"] = known(judgement.after);
		benchmark_form::write_interval(row, judgement.interval);
		row["percent"] = known(judgement.percent);
		row["p"] = known(judgement.p);
		row["verdict"] = benchmark_form::name_of(judgement.verdict);
		benchmark_form::write_reason(row, *host.ptr(), string_of(judgement.reason));
	}
	godot::Dictionary &data = comparison->data_;
	data["format"] = benchmark_form::COMPARISON_FORMAT;
	data["version"] = benchmark_form::VERSION;
	data["paired"] = paired;
	data["comparisons"] = compared;
	return comparison;
}

bool GubbinsBenchmarkComparison::has_verdict(const godot::String &verdict) const {
	const godot::Array comparisons = get_comparisons();
	for (int64_t index = 0; index < comparisons.size(); ++index) {
		const godot::Array changes = static_cast<godot::Dictionary>(comparisons[index])["changes"];
		for (int64_t change = 0; change < changes.size(); ++change) {
			if (static_cast<godot::Dictionary>(changes[change])["verdict"] == godot::Variant(verdict)) {
				return true;
			}
		}
	}
	return false;
}

bool GubbinsBenchmarkComparison::has_worse() const {
	const godot::Array comparisons = get_comparisons();
	for (int64_t index = 0; index < comparisons.size(); ++index) {
		const godot::Array changes = static_cast<godot::Dictionary>(comparisons[index])["changes"];
		for (int64_t place = 0; place < changes.size(); ++place) {
			const godot::Dictionary change = changes[place];
			if (change["verdict"] == godot::Variant(static_cast<bool>(change["higher_is_worse"]) ? "higher" : "lower")) {
				return true;
			}
		}
	}
	return false;
}

int64_t GubbinsBenchmarkComparison::get_rounds_needed() const {
	std::size_t tests = 0;
	const godot::Array comparisons = get_comparisons();
	for (int64_t index = 0; index < comparisons.size(); ++index) {
		const godot::Array changes = static_cast<godot::Dictionary>(comparisons[index])["changes"];
		for (int64_t place = 0; place < changes.size(); ++place) {
			const godot::Variant reason = static_cast<godot::Dictionary>(changes[place])["reason"];
			// A figure with runs too few to judge is judged once there are more; any other reason stays.
			tests += reason.get_type() == godot::Variant::NIL ||
							reason == godot::Variant(string_of(benchmark::REASON_TOO_FEW_RUNS)) ?
					1 :
					0;
		}
	}
	return static_cast<int64_t>(benchmark::rounds_for(tests));
}

int64_t GubbinsBenchmarkComparison::get_exit_code() const {
	if (has_worse()) {
		return benchmark_form::EXIT_FAIL;
	}
	return has_verdict("no_result") || get_comparisons().is_empty() ? benchmark_form::EXIT_NO_RESULT :
																	 benchmark_form::EXIT_PASS;
}

godot::String GubbinsBenchmarkComparison::to_json() const {
	return godot::JSON::stringify(data_, "\t", false);
}

godot::Error GubbinsBenchmarkComparison::save(const godot::String &path) const {
	return benchmark_form::write_text(path, to_json() + "\n");
}

godot::String GubbinsBenchmarkComparison::to_markdown(bool all) const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::Array comparisons = get_comparisons();
	godot::String text;
	for (int64_t index = 0; index < comparisons.size(); ++index) {
		const godot::Dictionary comparison = comparisons[index];
		const godot::String condition = benchmark_form::table_text(comparison["condition"]);
		const godot::String base = benchmark_form::table_text(comparison["base"]);
		text += (index > 0 ? "\n**" : "**") + condition + "**" +
				(static_cast<bool>(data_["paired"]) ?
								godot::String(" ") + host->translate_filled("against {base}", { { "base", base } }) :
								godot::String()) +
				"\n\n";
		const godot::Array mismatches = comparison["mismatches"];
		for (int64_t place = 0; place < mismatches.size(); ++place) {
			const godot::Dictionary mismatch = mismatches[place];
			text += "- " +
					host->translate_filled(static_cast<bool>(mismatch["allowed"]) ?
									"Differs, allowed: `{key}`, before {before}, after {after}" :
									"Differs: `{key}`, before {before}, after {after}",
							{ { "key", mismatch["key"] },
									{ "before", benchmark_form::table_text(godot::JSON::stringify(mismatch["before"])) },
									{ "after", benchmark_form::table_text(godot::JSON::stringify(mismatch["after"])) } }) +
					"\n";
		}
		if (!mismatches.is_empty()) {
			text += "\n";
		}
		godot::String rows;
		int64_t unchanged = 0;
		const godot::Array changes = comparison["changes"];
		for (int64_t place = 0; place < changes.size(); ++place) {
			const godot::Dictionary change = changes[place];
			const godot::String unit = change["unit"];
			const godot::String verdict = change["verdict"];
			// The time of a scope is what the game's author asked about, so it is never folded away.
			const bool is_scope_time = godot::String(change["figure"]).begins_with("scope.") && unit == "ms";
			if (verdict == "no_change" && !all && !is_scope_time && change["figure"] != comparison["main_figure"]) {
				++unchanged;
				continue;
			}
			godot::String moved = "-";
			if (change["estimate"].get_type() != godot::Variant::NIL) {
				moved = with_sign(change, "estimate", benchmark_form::cell(change, "estimate", unit));
				if (change["percent"].get_type() != godot::Variant::NIL) {
					moved += " (" + with_sign(change, "percent", benchmark_form::cell(change, "percent", "percent")) + ")";
				}
			}
			godot::String said;
			if (verdict == "lower" || verdict == "higher") {
				const bool is_higher = verdict == "higher";
				const bool higher_is_worse = change["higher_is_worse"];
				if (unit == "ms" && higher_is_worse) {
					said = host->translate(is_higher ? "Slower" : "Faster");
				} else if (is_higher == higher_is_worse) {
					said = host->translate(is_higher ? "Higher (worse)" : "Lower (worse)");
				} else {
					said = host->translate(is_higher ? "Higher (better)" : "Lower (better)");
				}
			} else if (verdict == "no_change") {
				const bool is_certain = static_cast<double>(change["p"]) <= benchmark::SIGNIFICANCE;
				const bool moved_at_all = static_cast<double>(change["estimate"]) != 0.0;
				said = host->translate(is_certain && moved_at_all ? "No change that matters" : "No significant change");
			} else {
				said = host->translate("No result") + ": " + godot::String(change["reason_text"]);
			}
			rows += "| `" + benchmark_form::table_text(change["figure"]) + "` " + godot::String(change["statistic"]) + " | " +
					benchmark_form::cell(change, "before", unit) + " | " + benchmark_form::cell(change, "after", unit) +
					" | " + moved + " | " + benchmark_form::table_text(said) + " |\n";
		}
		if (!rows.is_empty()) {
			text += "| " + host->translate("Figure") + " | " + host->translate("Before") + " | " +
					host->translate("After") + " | " + host->translate("Change") + " | " + host->translate("Verdict") +
					" |\n|---|---:|---:|---:|---|\n" + rows;
		}
		if (unchanged > 0) {
			text += "\n" + host->translate_filled("Other figures with no change to tell: {count}", { { "count", unchanged } }) +
					"\n";
		}
		godot::String messages;
		for (const auto &[key, word] : { std::pair("new_messages", "New"), std::pair("gone_messages", "Gone") }) {
			const godot::Array list = comparison[key];
			for (int64_t place = 0; place < list.size(); ++place) {
				messages += "- " + host->translate(word) + ": " + benchmark_form::message_text(list[place]) + "\n";
			}
		}
		if (!messages.is_empty()) {
			text += "\n" + host->translate("Errors and warnings of the game") + ":\n\n" + messages;
		}
	}
	return text;
}

} // namespace gubbins
