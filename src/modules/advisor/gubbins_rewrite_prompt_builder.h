#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include <godot_cpp/classes/ref.hpp>

#include "modules/advisor/logic/rewrite_target.h"
#include "modules/guide/gubbins_prompt_builder.h"

namespace gubbins {

/// Builds "Copy rewrite prompt" from a `GubbinsRewriteEvidence` whose advice has something to rewrite: every part of the
/// finding's own prompt, with the hot path, the advice on it, what it rests on and the public API to keep. It fills the
/// template of the advice's target (its own `prompt_template`, else the project's of `gubbins/advisor/templates`, else
/// the shipped one of `addons/gubbins/prompts/rewrite/`), with the same cap, cut and redaction as every prompt. What the
/// rewrite costs is its guidance's fixes and trade-offs. With the advisor module off it builds nothing (null).
class GubbinsRewritePromptBuilder : public GubbinsPromptBuilder {
	GDCLASS(GubbinsRewritePromptBuilder, GubbinsPromptBuilder)

protected:
	static void _bind_methods() {}

public:
	godot::Ref<GubbinsPrompt> build(const godot::Ref<GubbinsEvidence> &evidence) override;

protected:
	guide::TemplateKind template_kind() const override { return guide::TemplateKind::REWRITE; }
	godot::Ref<GubbinsPromptTemplate> default_template(const GubbinsEvidence &evidence) override;
	std::vector<guide::PromptBlock> blocks_of(const GubbinsEvidence &evidence, const GubbinsHost &host) const override;

private:
	/// Each target's template, loaded at its first prompt and kept.
	std::array<godot::Ref<GubbinsPromptTemplate>, static_cast<std::size_t>(advisor::Target::COUNT)> templates_;
};

} // namespace gubbins
