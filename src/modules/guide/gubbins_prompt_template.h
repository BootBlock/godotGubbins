#pragma once

#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/guide/logic/prompt.h"

namespace gubbins {

/// The text of the prompt "Copy prompt for an agent" builds, a text resource: agent-neutral Markdown (`text`) with
/// named placeholders (`{{rule_id}}`, `{{measurements}}`, each of `guide::FINDING_PLACEHOLDERS`) that the builder fills
/// from a finding, its rule, its guidance and the evidence, and the order its evidence is cut in to fit the size cap
/// (`cut_order`: placeholder names, cut first to last, each whole; a placeholder not named is never cut).
///
/// The shipped template is `addons/gubbins/prompts/default.tres`; a project names its own in the Project Setting
/// `gubbins/prompt/template`. A template of the kind `KIND_REWRITE`, a prompt to rewrite a finding's hot path, may name
/// `guide::REWRITE_PLACEHOLDERS` too. The text is parsed once, when it is set (and again when its kind changes); a fault
/// (a placeholder its kind may not name, a `{{` with no `}}`) is listed by `get_problems` with its line and column, and the placeholder is then kept as literal text.
class GubbinsPromptTemplate : public godot::Resource {
	GDCLASS(GubbinsPromptTemplate, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// What its prompt asks for.
	enum Kind {
		KIND_FINDING = static_cast<int>(guide::TemplateKind::FINDING), ///< Fix a finding.
		KIND_REWRITE = static_cast<int>(guide::TemplateKind::REWRITE), ///< Rewrite a finding's hot path.
	};

	void set_kind(Kind kind);
	Kind get_kind() const { return kind_; }
	void set_text(const godot::String &text);
	godot::String get_text() const { return text_; }
	void set_cut_order(const godot::PackedStringArray &order);
	godot::PackedStringArray get_cut_order() const { return cut_order_; }

	/// Each fault of the text and the cut order, one line each.
	godot::PackedStringArray get_problems() const;

	/// The template the project uses: the one `gubbins/prompt/template` names, else the shipped one; null (with an
	/// error) when neither loads.
	static godot::Ref<GubbinsPromptTemplate> configured();

	/// Native: the parsed text and the cut order, as the builder reads them.
	const guide::ParsedTemplate &parsed() const { return parsed_; }
	const std::vector<std::string> &cut_names() const { return cut_names_; }

private:
	/// Parses the text by the kind.
	void parse();

	Kind kind_ = KIND_FINDING;
	godot::String text_;
	godot::PackedStringArray cut_order_;
	guide::ParsedTemplate parsed_;
	std::vector<guide::TemplateFault> faults_;
	std::vector<std::string> cut_names_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsPromptTemplate::Kind);
