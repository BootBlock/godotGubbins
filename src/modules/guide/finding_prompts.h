#pragma once

#include <godot_cpp/classes/ref.hpp>

#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/gubbins_guidebook.h"
#include "modules/guide/gubbins_prompt_builder.h"
#include "modules/guide/gubbins_rewrite_source.h"

namespace gubbins {

/// The one place that decides what the two prompts of a finding are built from. The findings view's buttons, a script and
/// the agent's link all ask here, so a finding has the same text wherever it is read.
class FindingPrompts {
public:
	FindingPrompts();

	/// What "Copy prompt for an agent" is built from.
	GubbinsRewriteSource::Prepared task(const godot::Ref<GubbinsFinding> &finding) const;
	/// What "Copy rewrite prompt" is built from, with the advice of `source`. Both null where that is null or its advice is
	/// not ready.
	GubbinsRewriteSource::Prepared rewrite(
			const godot::Ref<GubbinsFinding> &finding, const godot::Ref<GubbinsRewriteSource> &source) const;

	/// The guidebook that both read (null: the shared one).
	void set_guidebook(const godot::Ref<GubbinsGuidebook> &guidebook) { builder_->set_guidebook(guidebook); }
	/// The builder of the first kind, which reads its template and the redactor once.
	const godot::Ref<GubbinsPromptBuilder> &builder() const { return builder_; }

private:
	godot::Ref<GubbinsPromptBuilder> builder_;
};

} // namespace gubbins
