#include "modules/advisor/gubbins_rewrite_prompt_builder.h"

#include <string>
#include <string_view>

#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_modules.h"
#include "core/load_resource.h"
#include "core/text.h"
#include "modules/advisor/advisor_settings.h"
#include "modules/advisor/gubbins_advice.h"
#include "modules/advisor/gubbins_rewrite_evidence.h"
#include "modules/advisor/logic/hot_path_metrics.h"
#include "modules/diagnose/gubbins_rule.h"
#include "modules/guide/guidance_text.h"
#include "modules/guide/prompt_blocks.h"

namespace gubbins {

namespace {

/// `lines`, already in the host's language, as a list: numbered where their order matters.
godot::String list_of(const godot::PackedStringArray &lines, bool numbered) {
	godot::String list;
	for (int64_t index = 0; index < lines.size(); ++index) {
		list += (numbered ? godot::String::num_int64(index + 1) + godot::String(". ") : godot::String("- ")) +
				lines[index] + godot::String("\n");
	}
	return list;
}

/// `lines` as a fenced block of GDScript.
godot::String code_block(const godot::String &lines) {
	return godot::String("```gdscript\n") + lines.trim_suffix("\n") + godot::String("\n```\n");
}

/// The advice's figures whose ids start with `prefix`, as a table.
godot::String figure_table(const BlockWriter &writer, const GubbinsAdvice &advice, std::string_view prefix) {
	godot::String table = godot::String("| ") + writer.tr("Figure") + godot::String(" | ") + writer.tr("Value") +
			godot::String(" |\n|---|---|\n");
	for (const auto &[id, value] : advice.content().figures) {
		if (!std::string_view(id).starts_with(prefix)) {
			continue;
		}
		const std::string text = advisor::metric_text(id, value);
		table += godot::String("| ") + markdown_code(string_of(id)) + godot::String(" | ") +
				(text.empty() ? writer.tr("not measured") : string_of(text)) + godot::String(" |\n");
	}
	return table;
}

/// The advice of `evidence`, or null where it is no rewrite's or there is nothing to rewrite.
godot::Ref<GubbinsAdvice> advice_of(const GubbinsEvidence &evidence) {
	const auto *rewrite = godot::Object::cast_to<GubbinsRewriteEvidence>(&evidence);
	const godot::Ref<GubbinsAdvice> advice =
			rewrite != nullptr ? rewrite->get_advice() : godot::Ref<GubbinsAdvice>();
	return advice.is_valid() && advice->has_rewrite() ? advice : godot::Ref<GubbinsAdvice>();
}

} // namespace

godot::Ref<GubbinsPrompt> GubbinsRewritePromptBuilder::build(const godot::Ref<GubbinsEvidence> &evidence) {
	if (!GubbinsModules::is_active(ADVISOR_MODULE) || evidence.is_null() || advice_of(**evidence).is_null()) {
		return godot::Ref<GubbinsPrompt>();
	}
	return GubbinsPromptBuilder::build(evidence);
}

godot::Ref<GubbinsPromptTemplate> GubbinsRewritePromptBuilder::default_template(const GubbinsEvidence &evidence) {
	const godot::Ref<GubbinsAdvice> advice = advice_of(evidence);
	ERR_FAIL_COND_V(advice.is_null(), godot::Ref<GubbinsPromptTemplate>());
	const advisor::Target target = advice->content().recommended->target;
	godot::Ref<GubbinsPromptTemplate> &held = templates_[static_cast<std::size_t>(target)];
	if (held.is_valid()) {
		return held;
	}
	const godot::String path = rewrite_template_path(target);
	held = load_if_exists<GubbinsPromptTemplate>(path);
	ERR_FAIL_COND_V_MSG(held.is_null(), held,
			"godotGubbins: the rewrite prompt template " + path + " does not exist or is not a GubbinsPromptTemplate.");
	for (const godot::String &problem : held->get_problems()) {
		ERR_PRINT("godotGubbins: the rewrite prompt template " + path + " has a fault: " + problem);
	}
	return held;
}

std::vector<guide::PromptBlock> GubbinsRewritePromptBuilder::blocks_of(
		const GubbinsEvidence &evidence, const GubbinsHost &host) const {
	BlockWriter writer(host);
	const godot::Ref<GubbinsRule> rule = evidence.get_finding()->get_rule();
	add_finding_blocks(
			writer, evidence, rule.is_valid() ? guidance(rule->get_guidance_id()) : godot::Ref<GubbinsGuidance>());

	const auto &rewrite = static_cast<const GubbinsRewriteEvidence &>(evidence);
	const GubbinsAdvice &advice = **rewrite.get_advice();
	writer.add("hot_path", advice.get_place());
	writer.add("source_lines",
			rewrite.get_source_lines().is_empty() ? writer.tr("Its source was not read. Find the scope by its name.") :
													code_block(rewrite.get_source_lines()));
	writer.add("recommended", advice.get_recommended() + godot::String(". ") + advice.get_why());
	writer.add("strength", advice.get_strength_text());
	writer.add("confidence", advice.get_confidence_text());
	writer.add("steps", list_of(advice.get_steps(), true));
	writer.add("why_not", list_of(advice.get_why_not(), false));
	writer.add("gain", advice.get_gain());
	const godot::Ref<GubbinsGuidance> costs = guidance(advice.get_guidance_id());
	writer.add("target_costs",
			costs.is_valid() ? guidance_fixes(host, costs->get_fixes()) :
							   writer.tr("No guidance is installed for this rewrite."));
	writer.add("signals", figure_table(writer, advice, "hot."));
	writer.add("static_read", figure_table(writer, advice, "static."));
	writer.add("sources", list_of(advice.get_sources(), false));
	writer.add("public_api",
			rewrite.get_public_api().is_empty() ?
					writer.tr("The script declares no public API of its own.") :
					code_block(godot::String("\n").join(rewrite.get_public_api())));
	return writer.take();
}

} // namespace gubbins
