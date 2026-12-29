#include "modules/guide/prompt_blocks.h"

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/baseline_list.h"
#include "core/figures/figure_catalogue.h"
#include "core/gubbins_sampler.h"
#include "core/logic/value_format.h"
#include "core/text.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/diagnose/gubbins_rule.h"
#include "modules/diagnose/live_metrics.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/guidance_text.h"
#include "modules/guide/gubbins_evidence.h"

namespace gubbins {

namespace {

/// Each placeholder that holds evidence, and the label that names it when it is cut.
constexpr std::array<std::pair<std::string_view, std::string_view>, 15> BLOCK_LABELS{ {
		{ "links", "documentation links" },
		{ "causes", "likely causes" },
		{ "fixes", "fixes" },
		{ "environment", "environment" },
		{ "first_checks", "first checks" },
		{ "scene", "scene and node paths" },
		{ "measurements", "measurements" },
		{ "source_lines", "source lines" },
		{ "steps", "steps before the rewrite" },
		{ "why_not", "why the other rewrites were not chosen" },
		{ "target_costs", "costs of the rewrite" },
		{ "signals", "signals" },
		{ "static_read", "reading of the source" },
		{ "sources", "sources of the evidence" },
		{ "public_api", "public API" },
} };

/// The diagnosis's window in seconds, and how often a sampled metric is read in it (the live metrics' rate).
constexpr int64_t USEC_A_SECOND = 1'000'000;
static_assert(GubbinsDiagnosis::INTERVAL_USEC % USEC_A_SECOND == 0, "the window is written in whole seconds");
static_assert(USEC_A_SECOND % FRAME_INTERVAL_USEC == 0, "the sampling rate is written as whole times a second");
constexpr int64_t WINDOW_SECONDS = GubbinsDiagnosis::INTERVAL_USEC / USEC_A_SECOND;
constexpr int64_t SAMPLES_A_SECOND = USEC_A_SECOND / FRAME_INTERVAL_USEC;

godot::String count(int64_t value) {
	return value_text(static_cast<double>(value), logic::ValueUnit::COUNT, 0);
}

std::string_view label_of(std::string_view name) {
	for (const auto &[block, label] : BLOCK_LABELS) {
		if (block == name) {
			return label;
		}
	}
	return name;
}

} // namespace

godot::String markdown_code(const godot::String &text) {
	return "`" + text + "`";
}

godot::String BlockWriter::tr(const char *text) const {
	return host_.translate(text);
}

godot::String BlockWriter::tr(const godot::String &text) const {
	return host_.translate(godot::StringName(text));
}

godot::String BlockWriter::tr(const char *text, std::initializer_list<GubbinsHost::Placeholder> values) const {
	return host_.translate_filled(text, values);
}

/// The metric whose change a second `id` is, or nothing where it is no such expression over one metric.
static godot::String metric_of_slope(const godot::String &id) {
	static constexpr const char *OPENING = "slope(";
	const bool is_whole = id.begins_with(OPENING) && id.find(")") == id.length() - 1;
	return is_whole ? id.trim_prefix(OPENING).get_slice(",", 0).strip_edges() : godot::String();
}

godot::String BlockWriter::value(const godot::String &id, double number) const {
	if (std::isnan(number)) {
		return tr("not measured");
	}
	if (const godot::String metric = metric_of_slope(id); !metric.is_empty()) {
		return tr("{amount} a second", { { "amount", value(metric, number) } });
	}
	const std::optional<Figure> figure = resolve_figure(utf8_of(id), host_);
	if (!figure.has_value() || figure->kind != FigureKind::VALUE) {
		return godot::String::num(number, 3);
	}
	return value_text(number, figure->unit, figure->precision);
}

godot::String BlockWriter::reading(const godot::String &id) const {
	if (!metric_of_slope(id).is_empty()) {
		return tr("how fast it changes, over the last windows");
	}
	const std::optional<Figure> figure = resolve_figure(utf8_of(id), host_);
	if (!figure.has_value()) {
		return tr("as the diagnosis read it");
	}
	switch (LiveMetrics::reading_of(*figure)) {
		case LiveMetrics::Reading::FRAME_MEAN:
			return tr("mean of every frame in the {seconds} s window", { { "seconds", count(WINDOW_SECONDS) } });
		case LiveMetrics::Reading::FRAMES_PER_SECOND:
			return tr("from the window's mean frame");
		case LiveMetrics::Reading::SAMPLED_MEAN:
			return tr("sampled {count} times a second, meaned over the window",
					{ { "count", count(SAMPLES_A_SECOND) } });
		case LiveMetrics::Reading::AT_END:
			break;
	}
	if (figure->source == FigureSource::SAMPLER) {
		return tr("over the last {count} frames, at the window's end",
				{ { "count", count(GubbinsSampler::WINDOW_FRAMES) } });
	}
	if (figure->source == FigureSource::BUDGET) {
		return tr("the game's budget");
	}
	return tr("at the window's end");
}

void BlockWriter::add(std::string_view name, const godot::String &text) {
	blocks_.push_back(
			guide::PromptBlock{ std::string(name), utf8_of(tr(string_of(label_of(name)))), utf8_of(text) });
}

namespace {

/// The baselines to compare a change with: those taken in `scene`, or that there is none, and how to take one.
godot::String baseline_text(const BlockWriter &writer, const godot::String &scene) {
	const ReadBaselines read = baseline_reader();
	if (read == nullptr) {
		return writer.tr("The project does not run godotGubbins' Benchmark module, so it has no baseline. Record the "
						 "figures above before you change anything.");
	}
	godot::String list;
	for (const BaselineNote &note : read()) {
		if (!scene.is_empty() && note.scene == scene) {
			list += "- " + writer.tr("{name}, of the benchmark {benchmark}",
								   { { "name", markdown_code(note.name) }, { "benchmark", markdown_code(note.benchmark) } }) +
					"\n";
		}
	}
	if (list.is_empty()) {
		return writer.tr("There is no baseline of this scene. Before you change anything, write a benchmark of it (a "
						 "{type} resource) and save a baseline:",
					   { { "type", markdown_code("GubbinsBenchmark") } }) +
				"\n\n`godot --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<path> "
				"--save-baseline=<name>`";
	}
	return writer.tr("Compare your change with a baseline of this scene:") + "\n\n" + list;
}

} // namespace

void add_finding_blocks(
		BlockWriter &writer, const GubbinsEvidence &evidence, const godot::Ref<GubbinsGuidance> &guidance) {
	const GubbinsFinding &finding = **evidence.get_finding();
	const godot::Ref<GubbinsRule> rule = finding.get_rule();

	writer.add("rule_id", finding.get_rule_id());
	writer.add("rule_title", rule.is_valid() ? writer.tr(godot::String(rule->get_title())) : finding.get_rule_id());
	writer.add("rule_version", rule.is_valid() ? godot::String::num_int64(rule->get_version()) : godot::String("1"));
	writer.add("severity",
			writer.tr(string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding.get_severity())))));
	writer.add("area", rule.is_valid() ? godot::String(rule->get_area()) : godot::String());
	writer.add("trigger", rule.is_valid() ? rule->get_trigger() : godot::String());
	writer.add("guidance_id", rule.is_valid() ? godot::String(rule->get_guidance_id()) : godot::String());
	writer.add("verdict", finding.get_verdict().is_empty() ? writer.tr("not measured") : finding.get_verdict());

	const double cost = finding.get_cost_ms();
	if (std::isnan(cost)) {
		writer.add("cost", writer.tr("not measured"));
	} else if (rule.is_valid() && rule->costs_no_frame_time()) {
		writer.add("cost", writer.tr("none in frame time"));
	} else {
		writer.add("cost",
				writer.tr("{cost} a frame over its budget",
						{ { "cost", value_text(cost, logic::ValueUnit::MILLISECONDS, 2) } }));
	}

	const godot::Dictionary measured = finding.get_evidence();
	if (measured.is_empty()) {
		writer.add("measurements", writer.tr("No measurements were captured."));
	} else {
		godot::String table = "| " + writer.tr("Metric") + " | " + writer.tr("Value") + " | " +
				writer.tr("How it was read") + " |\n|---|---|---|\n";
		const godot::Array ids = measured.keys();
		for (int64_t index = 0; index < ids.size(); ++index) {
			const godot::String id = ids[index];
			table += "| " + markdown_code(id) + " | " +
					writer.value(id, static_cast<double>(measured[ids[index]])) + " | " + writer.reading(id) + " |\n";
		}
		const godot::PackedStringArray places = finding.get_places();
		if (!places.is_empty()) {
			table += "\n" + writer.tr("Where it comes from:") + "\n";
			for (const godot::String &place : places) {
				table += "- " + markdown_code(place) + "\n";
			}
		}
		writer.add("measurements", table);
	}

	const godot::String headset = evidence.get_headset();
	writer.add("environment",
			"- " + writer.tr("Engine") + ": " + evidence.get_engine() + "\n- " + writer.tr("Renderer") + ": " +
					evidence.get_renderer() + "\n- " + writer.tr("Platform") + ": " + evidence.get_platform() +
					"\n- " + writer.tr("Processor") + ": " + evidence.get_cpu() + "\n- " + writer.tr("Graphics") +
					": " + evidence.get_gpu() + "\n- " + writer.tr("Memory") + ": " + evidence.get_memory() + "\n" +
					(headset.is_empty() ? godot::String() : "- " + writer.tr("Headset") + ": " + headset + "\n"));

	godot::String scene;
	if (!evidence.get_scene_path().is_empty()) {
		scene += "- " + writer.tr("Scene") + ": " + markdown_code(evidence.get_scene_path()) + "\n";
	}
	for (const godot::String &node : evidence.get_node_paths()) {
		scene += "- " + writer.tr("Node") + ": " + markdown_code(node) + "\n";
	}
	writer.add("scene", scene.is_empty() ? writer.tr("Not recorded.") : scene);
	writer.add("evidence_file",
			evidence.get_evidence_file().is_empty() ?
					godot::String() :
					writer.tr("The developer will attach the evidence bundle {file} (JSON, with the frame times beside it "
							  "as CSV of the same name).",
							{ { "file", markdown_code(evidence.get_evidence_file()) } }));

	writer.add("baseline", baseline_text(writer, evidence.get_scene_path()));

	if (guidance.is_null()) {
		const godot::String none = writer.tr("No guidance is installed for this rule.");
		for (const char *name : { "meaning", "causes", "first_checks", "fixes", "links" }) {
			writer.add(name, none);
		}
		writer.add("verify", guidance_verify(writer.host(), godot::String(), true));
		return;
	}
	writer.add("meaning", writer.tr(guidance->get_meaning()));
	writer.add("causes", guidance_list(writer.host(), guidance->get_causes(), false));
	writer.add("first_checks", guidance_list(writer.host(), guidance->get_first_checks(), true));
	writer.add("fixes", guidance_fixes(writer.host(), guidance->get_fixes()));

	const godot::TypedArray<GubbinsGuidanceLink> links = guidance->get_links();
	godot::String link_list;
	for (int64_t index = 0; index < links.size(); ++index) {
		const godot::Ref<GubbinsGuidanceLink> link = links[index];
		if (link.is_valid()) {
			link_list += "- [" + writer.tr(link->get_title()) + "](" + link->get_url() + ")\n";
		}
	}
	writer.add("links", link_list.is_empty() ? writer.tr("None given.") : link_list);

	writer.add("verify", guidance_verify(writer.host(), guidance->get_verify(), true));
}

} // namespace gubbins
