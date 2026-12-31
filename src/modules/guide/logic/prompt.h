#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/redactor.h"

namespace gubbins::guide {

/// What a template's prompt asks for, which decides the placeholders it may name.
enum class TemplateKind : std::uint8_t {
	FINDING, ///< Fix a finding: `FINDING_PLACEHOLDERS`.
	REWRITE, ///< Rewrite a finding's hot path: `REWRITE_PLACEHOLDERS` too.
};

/// Every placeholder a prompt template of either kind may name: the builder fills each, and a template that names any
/// other is at fault. `cut_notice` is the builder's own (what was cut to fit the cap); the rest come from the finding,
/// its rule, its guidance and the evidence.
inline constexpr std::array<std::string_view, 21> FINDING_PLACEHOLDERS{ "rule_id", "rule_title", "severity", "area", "cost",
	"verdict", "trigger", "guidance_id", "measurements", "environment", "scene", "evidence_file", "meaning", "causes",
	"first_checks", "fixes", "links", "verify", "baseline", "rule_version", "cut_notice" };

/// The placeholders only a rewrite's template may name, for only its evidence holds them: the hot path and its source,
/// the rewrite advised with its strength, confidence, steps, gain and costs, why the others were not, the numbers and
/// the static reading it rests on, their sources, and the public API to keep.
inline constexpr std::array<std::string_view, 13> REWRITE_PLACEHOLDERS{ "hot_path", "source_lines", "recommended",
	"strength", "confidence", "steps", "why_not", "gain", "target_costs", "signals", "static_read", "sources",
	"public_api" };

/// The placeholder the builder fills with what it cut.
inline constexpr std::string_view CUT_NOTICE = "cut_notice";

/// Whether a template of the kind `kind` may name the placeholder `name`.
bool is_placeholder(std::string_view name, TemplateKind kind);

/// One run of a template: literal text, or a placeholder's name.
struct TemplatePart {
	bool placeholder = false;
	std::string text;
};

/// A template parsed once: its runs, in order. A placeholder is `{{name}}`, the name letters, digits and `_`; any
/// other `{` is literal text.
struct ParsedTemplate {
	std::vector<TemplatePart> parts;
};

/// Why a template is at fault: the line and column of the fault (from 1) and what is wrong there.
struct TemplateFault {
	std::size_t line = 1;
	std::size_t column = 1;
	std::string reason;

	/// One line that says all of it: `line <n>, column <n>: <reason>`.
	std::string message() const;
};

/// Parses `text`, a template of the kind `kind`, into `parsed` and lists its faults in `faults`: a `{{` with no `}}` on
/// its line, a placeholder name that is empty or not one its kind may name. A faulty placeholder is kept as literal text,
/// so a template with a fault still builds.
void parse_template(
		std::string_view text, TemplateKind kind, ParsedTemplate &parsed, std::vector<TemplateFault> &faults);

/// A placeholder's content for one prompt, and the label that names it when it is cut ("documentation links").
struct PromptBlock {
	std::string name;
	std::string label;
	std::string text;
};

/// The words the builder writes of its own, in the player's language: what stands in a cut block's place, the start
/// of the notice that lists the cut blocks (their labels follow, joined by commas, then a full stop), and what ends a
/// prompt cut short.
struct PromptWording {
	std::string cut_block;
	std::string cut_notice;
	std::string truncated;
};

/// A prompt built: its text, its length in characters (Unicode code points), an estimate of its tokens, the blocks
/// cut to fit the cap (by name, in the order cut) and their labels as its cut notice writes them, the redactions made,
/// and whether even with every cuttable block cut it was over the cap and was cut short where a block starts.
struct BuiltPrompt {
	std::string text;
	std::size_t characters = 0;
	std::size_t tokens = 0;
	std::vector<std::string> cut;
	std::vector<std::string> cut_labels;
	logic::RedactionCounts redactions{};
	bool truncated = false;
};

/// The length of the UTF-8 `text` in Unicode code points (what an editor and Godot's `String.length` count).
std::size_t character_count(std::string_view text);

/// An estimate of the tokens a coding agent's model reads in `characters` characters: one a four characters, rounded
/// up. English prose and Markdown come to about four characters a token in the common tokenisers; it is an estimate
/// for the preview, not a count any one model gives.
std::size_t token_estimate(std::size_t characters);

/// Fills `parsed` with `blocks` (a placeholder with no block, or an empty one, is empty; `cut_notice` is the
/// builder's), redacts each block with `redactor`, and collapses any run of blank lines to one. Then, while the
/// redacted text is over `max_characters`, it cuts the next block of `cut_order` that has content (each placeholder
/// named there is cut whole, so a table or a list is never cut part-way) and builds again: the cut block's place says
/// `wording.cut_block`, and `cut_notice` lists every cut block's label. A prompt still over the cap once every block of
/// `cut_order` is cut is cut short where the last Markdown block that leaves room for `wording.truncated` starts (a
/// line after a blank line, outside a fenced code block, that goes on with no list or indented block before it), so a
/// table, a list or a code block is kept whole or left out, never cut part-way; `wording.truncated` ends it, as a block
/// of its own (cut to the cap where even it does not fit). Its redaction counts are those of the whole text before such
/// a cut.
BuiltPrompt build_prompt(const ParsedTemplate &parsed, std::span<const PromptBlock> blocks,
		std::span<const std::string> cut_order, std::size_t max_characters, const logic::Redactor &redactor,
		const PromptWording &wording);

/// All that a prompt is built from, with nothing of the engine's, so any thread can build it.
struct PromptParts {
	ParsedTemplate parsed;
	std::vector<PromptBlock> blocks;
	std::vector<std::string> cut_order;
	std::size_t max_characters = 0;
	logic::Redactor redactor;
	PromptWording wording;

	BuiltPrompt build() const { return build_prompt(parsed, blocks, cut_order, max_characters, redactor, wording); }
};

} // namespace gubbins::guide
