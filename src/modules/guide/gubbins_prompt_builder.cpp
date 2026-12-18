#include "modules/guide/gubbins_prompt_builder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/array.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_sampler.h"
#include "core/logic/value_format.h"
#include "core/text.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/live_metrics.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/guidance_text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

namespace {

/// Each placeholder that holds evidence, and the label that names it when it is cut.
constexpr std::array<std::pair<std::string_view, std::string_view>, 7> BLOCK_LABELS{ {
		{ "links", "documentation links" },
		{ "causes", "likely causes" },
		{ "fixes", "fixes" },
		{ "environment", "environment" },
		{ "first_checks", "first checks" },
		{ "scene", "scene and node paths" },
		{ "measurements", "measurements" },
} };

/// Builds one block's Markdown in the host's language.
class BlockWriter {
public:
	explicit BlockWriter(const GubbinsHost &host) : host_(host) {}

	godot::String tr(const char *text) const { return host_.translate(text); }
	godot::String tr(const godot::String &text) const { return host_.translate(godot::StringName(text)); }
	godot::String tr(const char *text, std::initializer_list<GubbinsHost::Placeholder> values) const {
		return host_.translate_filled(text, values);
	}

	/// `value` of the metric `id`, written as the figure catalogue writes it (its unit and precision), or as a bare
	/// number for a metric the catalogue does not know.
	godot::String value(const godot::String &id, double number) const {
		if (std::isnan(number)) {
			return tr("not measured");
		}
		const std::optional<Figure> figure = resolve_figure(utf8_of(id), host_);
		if (!figure.has_value() || figure->kind != FigureKind::VALUE) {
			return godot::String::num(number, 3);
		}
		return value_text(number, figure->unit, figure->precision);
	}

	/// How the diagnosis read the metric `id` over its window (the live metrics' own map).
	godot::String reading(const godot::String &id) const {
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

private:
	/// The diagnosis's window in seconds, and how often a sampled metric is read in it (the live metrics' rate).
	static constexpr int64_t USEC_A_SECOND = 1'000'000;
	static_assert(GubbinsDiagnosis::INTERVAL_USEC % USEC_A_SECOND == 0, "the window is written in whole seconds");
	static_assert(USEC_A_SECOND % FRAME_INTERVAL_USEC == 0, "the sampling rate is written as whole times a second");
	static constexpr int64_t WINDOW_SECONDS = GubbinsDiagnosis::INTERVAL_USEC / USEC_A_SECOND;
	static constexpr int64_t SAMPLES_A_SECOND = USEC_A_SECOND / FRAME_INTERVAL_USEC;

	static godot::String count(int64_t value) {
		return value_text(static_cast<double>(value), logic::ValueUnit::COUNT, 0);
	}

	const GubbinsHost &host_;
};

godot::String code(const godot::String &text) {
	return "`" + text + "`";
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

void GubbinsPrompt::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("get_text"), &GubbinsPrompt::get_text);
	ClassDB::bind_method(D_METHOD("get_character_count"), &GubbinsPrompt::get_character_count);
	ClassDB::bind_method(D_METHOD("get_max_characters"), &GubbinsPrompt::get_max_characters);
	ClassDB::bind_method(D_METHOD("get_token_estimate"), &GubbinsPrompt::get_token_estimate);
	ClassDB::bind_method(D_METHOD("get_redactions"), &GubbinsPrompt::get_redactions);
	ClassDB::bind_method(D_METHOD("get_cut"), &GubbinsPrompt::get_cut);
	ClassDB::bind_method(D_METHOD("get_cut_labels"), &GubbinsPrompt::get_cut_labels);
	ClassDB::bind_method(D_METHOD("is_truncated"), &GubbinsPrompt::is_truncated);
}

godot::Ref<GubbinsPrompt> GubbinsPrompt::of(const guide::BuiltPrompt &built, int64_t max_characters) {
	godot::Ref<GubbinsPrompt> prompt;
	prompt.instantiate();
	prompt->text_ = string_of(built.text);
	prompt->characters_ = static_cast<int64_t>(built.characters);
	prompt->max_characters_ = max_characters;
	prompt->tokens_ = static_cast<int64_t>(built.tokens);
	prompt->redactions_ = GubbinsRedactor::counts_of(built.redactions);
	for (const std::string &name : built.cut) {
		prompt->cut_.push_back(string_of(name));
	}
	for (const std::string &label : built.cut_labels) {
		prompt->cut_labels_.push_back(string_of(label));
	}
	prompt->truncated_ = built.truncated;
	return prompt;
}

void GubbinsPromptBuilder::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("build", "evidence"), &GubbinsPromptBuilder::build);
	ClassDB::bind_method(D_METHOD("set_prompt_template", "prompt_template"), &GubbinsPromptBuilder::set_prompt_template);
	ClassDB::bind_method(D_METHOD("get_prompt_template"), &GubbinsPromptBuilder::get_prompt_template);
	ClassDB::bind_method(D_METHOD("set_guidebook", "guidebook"), &GubbinsPromptBuilder::set_guidebook);
	ClassDB::bind_method(D_METHOD("get_guidebook"), &GubbinsPromptBuilder::get_guidebook);
	ClassDB::bind_method(D_METHOD("set_redactor", "redactor"), &GubbinsPromptBuilder::set_redactor);
	ClassDB::bind_method(D_METHOD("get_redactor"), &GubbinsPromptBuilder::get_redactor);
	ClassDB::bind_method(D_METHOD("set_max_characters", "characters"), &GubbinsPromptBuilder::set_max_characters);
	ClassDB::bind_method(D_METHOD("get_max_characters"), &GubbinsPromptBuilder::get_max_characters);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "prompt_template", godot::PROPERTY_HINT_RESOURCE_TYPE,
						 "GubbinsPromptTemplate"),
			"set_prompt_template", "get_prompt_template");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "guidebook", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsGuidebook",
						 godot::PROPERTY_USAGE_NONE),
			"set_guidebook", "get_guidebook");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "redactor", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsRedactor",
						 godot::PROPERTY_USAGE_NONE),
			"set_redactor", "get_redactor");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_characters"), "set_max_characters", "get_max_characters");
}

godot::Ref<GubbinsPrompt> GubbinsPromptBuilder::build(const godot::Ref<GubbinsEvidence> &evidence) {
	if (!GubbinsModules::is_active(GUIDE_MODULE) || evidence.is_null() || evidence->get_finding().is_null()) {
		return godot::Ref<GubbinsPrompt>();
	}
	godot::Ref<GubbinsPromptTemplate> used = prompt_template_;
	if (used.is_null()) {
		if (configured_template_.is_null()) {
			configured_template_ = GubbinsPromptTemplate::configured();
			if (configured_template_.is_valid()) {
				for (const godot::String &problem : configured_template_->get_problems()) {
					ERR_PRINT("godotGubbins: the prompt template has a fault: " + problem);
				}
			}
		}
		used = configured_template_;
	}
	if (used.is_null()) {
		return godot::Ref<GubbinsPrompt>();
	}
	godot::Ref<GubbinsRedactor> redactor = redactor_;
	if (redactor.is_null()) {
		if (game_redactor_.is_null()) {
			game_redactor_ = GubbinsRedactor::for_this_game();
		}
		redactor = game_redactor_;
	}
	const godot::Ref<GubbinsGuidebook> guidebook = guidebook_.is_valid() ? guidebook_ : GubbinsGuidebook::get_shared();
	const godot::Ref<GubbinsRule> rule = evidence->get_finding()->get_rule();
	const godot::Ref<GubbinsGuidance> guidance = guidebook.is_valid() && rule.is_valid() ?
			guidebook->get_guidance(rule->get_guidance_id()) :
			godot::Ref<GubbinsGuidance>();

	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const int64_t cap = std::max<int64_t>(max_characters_ > 0 ?
					max_characters_ :
					static_cast<int64_t>(godot::ProjectSettings::get_singleton()->get_setting(
							PROMPT_MAX_CHARACTERS_SETTING, DEFAULT_PROMPT_MAX_CHARACTERS)),
			1);
	const BlockWriter writer(*host.ptr());
	guide::PromptWording wording;
	wording.cut_block = utf8_of(writer.tr("_Cut to fit the prompt's size cap._"));
	wording.cut_notice = utf8_of("> **" +
			writer.tr("Cut to fit the size cap of {count} characters",
					{ { "count", value_text(static_cast<double>(cap), logic::ValueUnit::COUNT, 0) } }) +
			":** ");
	wording.truncated = utf8_of(writer.tr("_The prompt was cut short here to fit its size cap._"));

	const std::vector<guide::PromptBlock> blocks = blocks_of(**evidence, guidance, *host.ptr());
	const guide::BuiltPrompt built = guide::build_prompt(used->parsed(), blocks, used->cut_names(),
			static_cast<std::size_t>(cap), redactor->rules(), wording);
	return GubbinsPrompt::of(built, cap);
}

std::vector<guide::PromptBlock> GubbinsPromptBuilder::blocks_of(const GubbinsEvidence &evidence,
		const godot::Ref<GubbinsGuidance> &guidance, const GubbinsHost &host) {
	const BlockWriter writer(host);
	const GubbinsFinding &finding = **evidence.get_finding();
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	std::vector<guide::PromptBlock> blocks;
	// A block's label, which only a cut notice writes, passes the host's `translate` here, the one place it is written.
	const auto add = [&blocks, &writer](std::string_view name, const godot::String &text) {
		blocks.push_back(guide::PromptBlock{ std::string(name), utf8_of(writer.tr(string_of(label_of(name)))),
				utf8_of(text) });
	};

	add("rule_id", finding.get_rule_id());
	add("rule_title", rule.is_valid() ? writer.tr(godot::String(rule->get_title())) : finding.get_rule_id());
	add("rule_version", rule.is_valid() ? godot::String::num_int64(rule->get_version()) : godot::String("1"));
	add("severity",
			writer.tr(string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding.get_severity())))));
	add("area", rule.is_valid() ? godot::String(rule->get_area()) : godot::String());
	add("trigger", rule.is_valid() ? rule->get_trigger() : godot::String());
	add("guidance_id", rule.is_valid() ? godot::String(rule->get_guidance_id()) : godot::String());
	add("verdict", finding.get_verdict().is_empty() ? writer.tr("not measured") : finding.get_verdict());

	const double cost = finding.get_cost_ms();
	if (std::isnan(cost)) {
		add("cost", writer.tr("not measured"));
	} else if (cost <= 0.0) {
		add("cost", writer.tr("none in frame time"));
	} else {
		add("cost", writer.tr("{cost} a frame over its budget",
							{ { "cost", value_text(cost, logic::ValueUnit::MILLISECONDS, 2) } }));
	}

	const godot::Dictionary measured = finding.get_evidence();
	if (measured.is_empty()) {
		add("measurements", writer.tr("No measurements were captured."));
	} else {
		godot::String table = "| " + writer.tr("Metric") + " | " + writer.tr("Value") + " | " +
				writer.tr("How it was read") + " |\n|---|---|---|\n";
		const godot::Array ids = measured.keys();
		for (int64_t index = 0; index < ids.size(); ++index) {
			const godot::String id = ids[index];
			table += "| " + code(id) + " | " + writer.value(id, static_cast<double>(measured[ids[index]])) + " | " +
					writer.reading(id) + " |\n";
		}
		add("measurements", table);
	}

	add("environment", "- " + writer.tr("Engine") + ": " + evidence.get_engine() + "\n- " + writer.tr("Renderer") +
					": " + evidence.get_renderer() + "\n- " + writer.tr("Platform") + ": " + evidence.get_platform() +
					"\n- " + writer.tr("Processor") + ": " + evidence.get_cpu() + "\n- " + writer.tr("Graphics") +
					": " + evidence.get_gpu() + "\n- " + writer.tr("Memory") + ": " + evidence.get_memory() + "\n");

	godot::String scene;
	if (!evidence.get_scene_path().is_empty()) {
		scene += "- " + writer.tr("Scene") + ": " + code(evidence.get_scene_path()) + "\n";
	}
	for (const godot::String &node : evidence.get_node_paths()) {
		scene += "- " + writer.tr("Node") + ": " + code(node) + "\n";
	}
	add("scene", scene.is_empty() ? writer.tr("Not recorded.") : scene);
	add("evidence_file", evidence.get_evidence_file().is_empty() ?
					godot::String() :
					writer.tr("The developer will attach the evidence bundle {file} (JSON, with the frame times beside it "
							  "as CSV of the same name).",
							{ { "file", code(evidence.get_evidence_file()) } }));

	if (guidance.is_null()) {
		const godot::String none = writer.tr("No guidance is installed for this rule.");
		for (const char *name : { "meaning", "causes", "first_checks", "fixes", "links" }) {
			add(name, none);
		}
		add("verify", guidance_verify(host, godot::String(), true));
		return blocks;
	}
	add("meaning", writer.tr(guidance->get_meaning()));
	add("causes", guidance_list(host, guidance->get_causes(), false));
	add("first_checks", guidance_list(host, guidance->get_first_checks(), true));
	add("fixes", guidance_fixes(host, guidance->get_fixes()));

	const godot::TypedArray<GubbinsGuidanceLink> links = guidance->get_links();
	godot::String link_list;
	for (int64_t index = 0; index < links.size(); ++index) {
		const godot::Ref<GubbinsGuidanceLink> link = links[index];
		if (link.is_valid()) {
			link_list += "- [" + writer.tr(link->get_title()) + "](" + link->get_url() + ")\n";
		}
	}
	add("links", link_list.is_empty() ? writer.tr("None given.") : link_list);

	add("verify", guidance_verify(host, guidance->get_verify(), true));
	return blocks;
}

} // namespace gubbins
