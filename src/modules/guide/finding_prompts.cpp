#include "modules/guide/finding_prompts.h"

#include "modules/guide/gubbins_evidence.h"

namespace gubbins {

FindingPrompts::FindingPrompts() {
	builder_.instantiate();
}

GubbinsRewriteSource::Prepared FindingPrompts::task(const godot::Ref<GubbinsFinding> &finding) const {
	return { GubbinsEvidence::gather(finding), builder_ };
}

GubbinsRewriteSource::Prepared FindingPrompts::rewrite(
		const godot::Ref<GubbinsFinding> &finding, const godot::Ref<GubbinsRewriteSource> &source) const {
	GubbinsRewriteSource::Prepared prepared =
			source.is_valid() ? source->prepare(finding) : GubbinsRewriteSource::Prepared{};
	if (prepared.evidence.is_null() || prepared.builder.is_null()) {
		return {};
	}
	if (const godot::Ref<GubbinsGuidebook> guidebook = builder_->get_guidebook(); guidebook.is_valid()) {
		prepared.builder->set_guidebook(guidebook);
	}
	return prepared;
}

} // namespace gubbins
