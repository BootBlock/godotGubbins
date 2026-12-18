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
#include "modules/diagnose/live_metrics.h"
#include "modules/diagnose/logic/rule_engine.h"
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
		return formatted(number, figure->unit, figure->precision);
	}

	static godot::String formatted(double number, logic::ValueUnit unit, int precision) {
		std::array<char, logic::MAX_FORMATTED> text{};
		const std::size_t length =
				logic::format(logic::quantise(number, unit, precision), unit, precision, text.data(), text.size());
		return godot::String::utf8(text.data(), static_cast<int64_t>(length));
	}

	/// How the diagnosis read the metric `id` over its window (the live metrics' own map).
	godot::String reading(const godot::String &id) const {
		const std::optional<Figure> figure = resolve_figure(utf8_of(id), host_);
		if (!figure.has_value()) {
			return tr("as the diagnosis read it");
		}
		switch (LiveMetrics::reading_of(*figure)) {
			case LiveMetrics::Reading::FRAME_MEAN:
				return tr("mean of every frame in the 1 s window");
			case LiveMetrics::Reading::FRAMES_PER_SECOND:
				return tr("from the window's mean frame");
			case LiveMetrics::Reading::SAMPLED_MEAN:
				return tr("sampled 4 times a second, meaned over the window");
			case LiveMetrics::Reading::AT_END:
				break;
		}
		if (figure->source == FigureSource::SAMPLER) {
			return tr("over the last") + " " + formatted(static_cast<double>(GubbinsSampler::WINDOW_FRAMES),
														  logic::ValueUnit::COUNT, 0) +
					" " + tr("frames, at the window's end");
		}
		if (figure->source == FigureSource::BUDGET) {
			return tr("the game's budget");
		}
		return tr("at the window's end");
	}

	/// A bulleted (or, when `numbered`, a numbered) list of `items`, each translated; "None given." for none.
	godot::String list(const godot::PackedStringArray &items, bool numbered) const {
		if (items.is_empty()) {
			return tr("None given.");
		}
		godot::String out;
		for (int64_t index = 0; index < items.size(); ++index) {
			out += (numbered ? godot::String::num_int64(index + 1) + ". " : godot::String("- ")) + tr(items[index]) +
					"\n";
		}
		return out;
	}

private:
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
	ClassDB::bind_method(D_METHOD("get_token_estimate"), &GubbinsPrompt::get_token_estimate);
	ClassDB::bind_method(D_METHOD("get_redactions"), &GubbinsPrompt::get_redactions);
	ClassDB::bind_method(D_METHOD("get_cut"), &GubbinsPrompt::get_cut);
	ClassDB::bind_method(D_METHOD("is_truncated"), &GubbinsPrompt::is_truncated);
}

godot::Ref<GubbinsPrompt> GubbinsPrompt::of(const guide::BuiltPrompt &built) {
	godot::Ref<GubbinsPrompt> prompt;
	prompt.instantiate();
	prompt->text_ = string_of(built.text);
	prompt->characters_ = static_cast<int64_t>(built.characters);
	prompt->tokens_ = static_cast<int64_t>(built.tokens);
	prompt->redactions_ = GubbinsRedactor::counts_of(built.redactions);
	for (const std::string &name : built.cut) {
		prompt->cut_.push_back(string_of(name));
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
	const int64_t cap = max_characters_ > 0 ? max_characters_ :
											  static_cast<int64_t>(godot::ProjectSettings::get_singleton()->get_setting(
													  PROMPT_MAX_CHARACTERS_SETTING, DEFAULT_PROMPT_MAX_CHARACTERS));
	const BlockWriter writer(*host.ptr());
	guide::PromptWording wording;
	wording.cut_block = utf8_of(writer.tr("_Cut to fit the prompt's size cap._"));
	wording.cut_notice = utf8_of("> **" + writer.tr("Cut to fit the size cap of") + " " +
			BlockWriter::formatted(static_cast<double>(cap), logic::ValueUnit::COUNT, 0) + " " + writer.tr("characters") +
			":** ");
	wording.truncated = utf8_of(writer.tr("_The prompt was cut short here to fit its size cap._"));

	const std::vector<guide::PromptBlock> blocks = blocks_of(**evidence, guidance, *host.ptr());
	const guide::BuiltPrompt built = guide::build_prompt(used->parsed(), blocks, used->cut_names(),
			static_cast<std::size_t>(std::max<int64_t>(cap, 1)), redactor->rules(), wording);
	return GubbinsPrompt::of(built);
}

std::vector<guide::PromptBlock> GubbinsPromptBuilder::blocks_of(const GubbinsEvidence &evidence,
		const godot::Ref<GubbinsGuidance> &guidance, const GubbinsHost &host) {
	const BlockWriter writer(host);
	const GubbinsFinding &finding = **evidence.get_finding();
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	std::vector<guide::PromptBlock> blocks;
	const auto add = [&blocks](std::string_view name, const godot::String &text) {
		blocks.push_back(guide::PromptBlock{ std::string(name), std::string(label_of(name)), utf8_of(text) });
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
		add("cost", BlockWriter::formatted(cost, logic::ValueUnit::MILLISECONDS, 2) + " " +
						writer.tr("a frame over its budget"));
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
					writer.tr("The developer will attach the evidence bundle") + " " +
							code(evidence.get_evidence_file()) + " " +
							writer.tr("(JSON, with the frame times beside it as CSV of the same name)."));

	if (guidance.is_null()) {
		const godot::String none = writer.tr("No guidance is installed for this rule.");
		for (const char *name : { "meaning", "causes", "first_checks", "fixes", "links" }) {
			add(name, none);
		}
		add("verify", writer.tr("The fix is done when the finding is no longer raised."));
		return blocks;
	}
	add("meaning", writer.tr(guidance->get_meaning()));
	add("causes", writer.list(guidance->get_causes(), false));
	add("first_checks", writer.list(guidance->get_first_checks(), true));

	const godot::TypedArray<GubbinsGuidanceFix> fixes = guidance->get_fixes();
	godot::String fix_list;
	for (int64_t index = 0; index < fixes.size(); ++index) {
		const godot::Ref<GubbinsGuidanceFix> fix = fixes[index];
		if (fix.is_valid()) {
			fix_list += godot::String::num_int64(index + 1) + ". " + writer.tr(fix->get_action()) + " " +
					writer.tr("Trade-off:") + " " + writer.tr(fix->get_trade_off()) + "\n";
		}
	}
	add("fixes", fix_list.is_empty() ? writer.tr("None given.") : fix_list);

	const godot::TypedArray<GubbinsGuidanceLink> links = guidance->get_links();
	godot::String link_list;
	for (int64_t index = 0; index < links.size(); ++index) {
		const godot::Ref<GubbinsGuidanceLink> link = links[index];
		if (link.is_valid()) {
			link_list += "- [" + writer.tr(link->get_title()) + "](" + link->get_url() + ")\n";
		}
	}
	add("links", link_list.is_empty() ? writer.tr("None given.") : link_list);

	const godot::String verify = guidance->get_verify().strip_edges();
	add("verify", verify.is_empty() ?
					writer.tr("The fix is done when the finding is no longer raised.") :
					writer.tr("Once the finding resolves, the suite marks it verified when this has held for its "
							  "sustain window (its own `for`, else the rule's):") +
							"\n\n```\n" + verify + "\n```\n");
	return blocks;
}

} // namespace gubbins
