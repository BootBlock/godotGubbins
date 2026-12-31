#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_redactor.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_guidance.h"
#include "modules/guide/gubbins_guidebook.h"
#include "modules/guide/gubbins_prompt_template.h"
#include "modules/guide/logic/prompt.h"

namespace gubbins {

class GubbinsHost;

/// A prompt built for an agent, as the preview shows it: its exact text, its length in characters, the size cap it was
/// built to, an estimate of its tokens (characters / 4, rounded up: `guide::token_estimate`), what was redacted (each
/// kind's name to its count, 0 included), the placeholders cut to fit the cap (in the order cut) and their labels as
/// its cut notice writes them (in the host's language), and whether it was still over the cap with every cuttable
/// block cut and was cut short between blocks.
class GubbinsPrompt : public godot::RefCounted {
	GDCLASS(GubbinsPrompt, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The prompt of "Copy prompt for an agent" for `finding`, or null while the guide module is off.
	static godot::Ref<GubbinsPrompt> of_finding(const godot::Ref<GubbinsFinding> &finding);
	/// The prompt of "Copy rewrite prompt" for `finding`, or null where no advice on it is ready.
	static godot::Ref<GubbinsPrompt> of_rewrite(const godot::Ref<GubbinsFinding> &finding);

	godot::String get_text() const { return text_; }
	int64_t get_character_count() const { return characters_; }
	int64_t get_max_characters() const { return max_characters_; }
	int64_t get_token_estimate() const { return tokens_; }
	godot::Dictionary get_redactions() const { return redactions_; }
	godot::PackedStringArray get_cut() const { return cut_; }
	godot::PackedStringArray get_cut_labels() const { return cut_labels_; }
	bool is_truncated() const { return truncated_; }

	/// Native: the prompt `built` made to the cap `max_characters`.
	static godot::Ref<GubbinsPrompt> of(const guide::BuiltPrompt &built, int64_t max_characters);

private:
	godot::String text_;
	int64_t characters_ = 0;
	int64_t max_characters_ = 0;
	int64_t tokens_ = 0;
	godot::Dictionary redactions_;
	godot::PackedStringArray cut_;
	godot::PackedStringArray cut_labels_;
	bool truncated_ = false;
};

/// Builds "Copy prompt for an agent": agent-neutral Markdown that states the task, the evidence (where the game ran,
/// the measured numbers and how each was read, the "Bound by" verdict, the scene and node paths), the rule and its
/// guidance (what it means, the likely causes, what to check first, the fixes with their trade-offs, the documentation
/// links), how to verify the fix and re-measure with the suite, the constraints and the definition of done.
///
/// It fills a `GubbinsPromptTemplate` (its `template`, else the project's, `GubbinsPromptTemplate.configured()`), cuts
/// evidence by the template's `cut_order` until the text fits `max_characters` (0: the Project Setting
/// `gubbins/prompt/max_characters`, 12,000 by default), never part-way through a block, and saying what it cut, and
/// runs its `redactor` (null: `GubbinsRedactor.for_this_game()`, made once) on the whole text after the fill. The
/// guidance comes from its `guidebook` (null: the shared one). Every text of its own and of the guidance passes the
/// host's `translate`. With the guide module off it builds nothing (null).
///
/// A native subclass builds another kind of prompt through the same cap, cut and redaction: it says which kind of
/// template it fills, which template it takes by default, and what fills it.
class GubbinsPromptBuilder : public godot::RefCounted {
	GDCLASS(GubbinsPromptBuilder, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The prompt of `evidence`'s finding, or null (with nothing done) while the guide module is off, or with no
	/// finding or template, or (with an error) with a template of another kind.
	virtual godot::Ref<GubbinsPrompt> build(const godot::Ref<GubbinsEvidence> &evidence);

	/// Native: what `build` builds the prompt of `evidence` from, or nothing where it answers null. The main thread's,
	/// because the texts pass the host's `translate`. Any thread can build the prompt from it.
	std::optional<guide::PromptParts> parts_of(const godot::Ref<GubbinsEvidence> &evidence);

	void set_prompt_template(const godot::Ref<GubbinsPromptTemplate> &prompt_template) {
		prompt_template_ = prompt_template;
	}
	godot::Ref<GubbinsPromptTemplate> get_prompt_template() const { return prompt_template_; }
	void set_guidebook(const godot::Ref<GubbinsGuidebook> &guidebook) { guidebook_ = guidebook; }
	godot::Ref<GubbinsGuidebook> get_guidebook() const { return guidebook_; }
	void set_redactor(const godot::Ref<GubbinsRedactor> &redactor) { redactor_ = redactor; }
	godot::Ref<GubbinsRedactor> get_redactor() const { return redactor_; }
	/// The size cap in characters; 0 reads the Project Setting. The cap a prompt was built to is its own
	/// (`GubbinsPrompt.get_max_characters`).
	void set_max_characters(int64_t characters) { max_characters_ = characters; }
	int64_t get_max_characters() const { return max_characters_; }

protected:
	/// The kind of template it fills.
	virtual guide::TemplateKind template_kind() const { return guide::TemplateKind::FINDING; }
	/// The template of a prompt for `evidence` where it has none of its own (null, with an error, for none): the
	/// project's.
	virtual godot::Ref<GubbinsPromptTemplate> default_template(const GubbinsEvidence &evidence);
	/// Each placeholder's block for `evidence`, whose finding is set, in the language of `host`.
	virtual std::vector<guide::PromptBlock> blocks_of(const GubbinsEvidence &evidence, const GubbinsHost &host) const;
	/// The guidance `id` of its guidebook, or null.
	godot::Ref<GubbinsGuidance> guidance(const godot::StringName &id) const;

private:
	godot::Ref<GubbinsPromptTemplate> prompt_template_;
	godot::Ref<GubbinsGuidebook> guidebook_;
	godot::Ref<GubbinsRedactor> redactor_;
	int64_t max_characters_ = 0;
	/// What a null `template` and `redactor` stand for, each made at the first build and kept.
	godot::Ref<GubbinsPromptTemplate> configured_template_;
	godot::Ref<GubbinsRedactor> game_redactor_;
};

} // namespace gubbins
