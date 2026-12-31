#include "modules/guide/gubbins_prompt_builder.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_modules.h"
#include "core/logic/value_format.h"
#include "core/project_setting.h"
#include "core/text.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/diagnose/gubbins_rule.h"
#include "modules/guide/finding_prompts.h"
#include "modules/guide/guide_settings.h"
#include "modules/guide/prompt_blocks.h"

namespace gubbins {

void GubbinsPrompt::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsPrompt", D_METHOD("of_finding", "finding"), &GubbinsPrompt::of_finding);
	ClassDB::bind_static_method("GubbinsPrompt", D_METHOD("of_rewrite", "finding"), &GubbinsPrompt::of_rewrite);
	ClassDB::bind_method(D_METHOD("get_text"), &GubbinsPrompt::get_text);
	ClassDB::bind_method(D_METHOD("get_character_count"), &GubbinsPrompt::get_character_count);
	ClassDB::bind_method(D_METHOD("get_max_characters"), &GubbinsPrompt::get_max_characters);
	ClassDB::bind_method(D_METHOD("get_token_estimate"), &GubbinsPrompt::get_token_estimate);
	ClassDB::bind_method(D_METHOD("get_redactions"), &GubbinsPrompt::get_redactions);
	ClassDB::bind_method(D_METHOD("get_cut"), &GubbinsPrompt::get_cut);
	ClassDB::bind_method(D_METHOD("get_cut_labels"), &GubbinsPrompt::get_cut_labels);
	ClassDB::bind_method(D_METHOD("is_truncated"), &GubbinsPrompt::is_truncated);
}

godot::Ref<GubbinsPrompt> GubbinsPrompt::of_finding(const godot::Ref<GubbinsFinding> &finding) {
	const GubbinsRewriteSource::Prepared prepared = FindingPrompts().task(finding);
	return prepared.builder->build(prepared.evidence);
}

godot::Ref<GubbinsPrompt> GubbinsPrompt::of_rewrite(const godot::Ref<GubbinsFinding> &finding) {
	const GubbinsRewriteSource::Prepared prepared =
			FindingPrompts().rewrite(finding, GubbinsRewriteSource::get_serving());
	return prepared.builder.is_valid() ? prepared.builder->build(prepared.evidence) : godot::Ref<GubbinsPrompt>();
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
	const std::optional<guide::PromptParts> parts = parts_of(evidence);
	return parts.has_value() ? GubbinsPrompt::of(parts->build(), static_cast<int64_t>(parts->max_characters)) :
							   godot::Ref<GubbinsPrompt>();
}

std::optional<guide::PromptParts> GubbinsPromptBuilder::parts_of(const godot::Ref<GubbinsEvidence> &evidence) {
	if (!GubbinsModules::is_active(GUIDE_MODULE) || evidence.is_null() || evidence->get_finding().is_null()) {
		return std::nullopt;
	}
	const godot::Ref<GubbinsPromptTemplate> used =
			prompt_template_.is_valid() ? prompt_template_ : default_template(**evidence);
	if (used.is_null()) {
		return std::nullopt;
	}
	ERR_FAIL_COND_V_MSG(static_cast<guide::TemplateKind>(used->get_kind()) != template_kind(),
			std::nullopt, "GubbinsPromptBuilder: its prompt template is for another kind of prompt.");
	godot::Ref<GubbinsRedactor> redactor = redactor_;
	if (redactor.is_null()) {
		if (game_redactor_.is_null()) {
			game_redactor_ = GubbinsRedactor::for_this_game();
		}
		redactor = game_redactor_;
	}
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const int64_t cap = std::max<int64_t>(max_characters_ > 0 ?
					max_characters_ :
					read_setting(PROMPT_MAX_CHARACTERS_SETTING, DEFAULT_PROMPT_MAX_CHARACTERS),
			1);
	const BlockWriter writer(*host.ptr());
	guide::PromptWording wording;
	wording.cut_block = utf8_of(writer.tr("_Cut to fit the prompt's size cap._"));
	wording.cut_notice = utf8_of("> **" +
			writer.tr("Cut to fit the size cap of {count} characters",
					{ { "count", value_text(static_cast<double>(cap), logic::ValueUnit::COUNT, 0) } }) +
			":** ");
	wording.truncated = utf8_of(writer.tr("_The prompt was cut short here to fit its size cap._"));

	return guide::PromptParts{ used->parsed(), blocks_of(**evidence, *host.ptr()), used->cut_names(),
		static_cast<std::size_t>(cap), redactor->rules(), std::move(wording) };
}

godot::Ref<GubbinsPromptTemplate> GubbinsPromptBuilder::default_template(const GubbinsEvidence & /*evidence*/) {
	if (configured_template_.is_null()) {
		configured_template_ = GubbinsPromptTemplate::configured();
		if (configured_template_.is_valid()) {
			for (const godot::String &problem : configured_template_->get_problems()) {
				ERR_PRINT("godotGubbins: the prompt template has a fault: " + problem);
			}
		}
	}
	return configured_template_;
}

std::vector<guide::PromptBlock> GubbinsPromptBuilder::blocks_of(
		const GubbinsEvidence &evidence, const GubbinsHost &host) const {
	const godot::Ref<GubbinsRule> rule = evidence.get_finding()->get_rule();
	BlockWriter writer(host);
	add_finding_blocks(
			writer, evidence, rule.is_valid() ? guidance(rule->get_guidance_id()) : godot::Ref<GubbinsGuidance>());
	return writer.take();
}

godot::Ref<GubbinsGuidance> GubbinsPromptBuilder::guidance(const godot::StringName &id) const {
	const godot::Ref<GubbinsGuidebook> guidebook = guidebook_.is_valid() ? guidebook_ : GubbinsGuidebook::get_shared();
	return guidebook.is_valid() ? guidebook->get_guidance(id) : godot::Ref<GubbinsGuidance>();
}

} // namespace gubbins
