// Pins the prompt's template, its fill and its cut to the size cap. The regressions each catches: a placeholder left
// unfilled or filled with another's block; an unknown placeholder, an empty one or a `{{` with no `}}` that passes in
// silence, or whose fault names the wrong line or column; a finding's template that takes a rewrite's
// placeholder, which nothing would fill, or a rewrite's that refuses one of either; an empty block that leaves a run of
// blank lines; a prompt over its cap; a cut that takes part of a table, or blocks out of the template's order, or a block that was not
// needed; a last-resort cut that lands inside a table, a list or a code block; a cut that the prompt does not name;
// redaction that misses the blocks or the template, or whose counts are lost; a length counted in
// bytes rather than characters; and a token estimate that is not characters / 4 rounded up.
#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <vector>

#include "core/logic/redactor.h"
#include "secret_texts.h"
#include "modules/guide/logic/prompt.h"

using gubbins::guide::build_prompt;
using gubbins::guide::BuiltPrompt;
using gubbins::guide::character_count;
using gubbins::guide::parse_template;
using gubbins::guide::ParsedTemplate;
using gubbins::guide::PromptBlock;
using gubbins::guide::PromptWording;
using gubbins::guide::TemplateFault;
using gubbins::guide::TemplateKind;
using gubbins::guide::token_estimate;
using gubbins::logic::RedactionInputs;
using gubbins::logic::RedactionKind;
using gubbins::logic::Redactor;

namespace {

ParsedTemplate parsed(const std::string &text) {
	ParsedTemplate result;
	std::vector<TemplateFault> faults;
	parse_template(text, TemplateKind::FINDING, result, faults);
	REQUIRE(faults.empty());
	return result;
}

PromptWording wording() {
	return PromptWording{ "(cut)", "Cut: ", "(cut short)" };
}

/// A table of `rows` rows, each `| row <n> | value |`.
std::string table(int rows) {
	std::string text = "| Row | Value |\n|---|---|\n";
	for (int row = 0; row < rows; ++row) {
		text += "| row " + std::to_string(row) + " | " + std::to_string(row * 7) + " |\n";
	}
	return text;
}

std::vector<PromptBlock> blocks() {
	return {
		PromptBlock{ "rule_id", "", "GPU-EXAMPLE-001" },
		PromptBlock{ "measurements", "measurements", table(20) },
		PromptBlock{ "links", "documentation links", "- [Performance](https://docs.godotengine.org/en/stable/)\n" },
		PromptBlock{ "causes", "likely causes", "- Many lights.\n- Large shadow maps.\n" },
		PromptBlock{ "scene", "scene", "" },
	};
}

const std::string TEMPLATE = "# Fix {{rule_id}}\n\n{{cut_notice}}\n\n## Measured\n\n{{measurements}}\n\n## Scene\n\n"
							 "{{scene}}\n\n## Causes\n\n{{causes}}\n\n## Links\n\n{{links}}\n\nDone when {{rule_id}} "
							 "stays quiet.\n";

} // namespace

TEST_CASE("a template parses into its runs and placeholders, and reports each fault by line and column") {
	ParsedTemplate result;
	std::vector<TemplateFault> faults;
	parse_template("A {{rule_id}} b {not one} {{severity}}", TemplateKind::FINDING, result, faults);
	CHECK(faults.empty());
	REQUIRE(result.parts.size() == 4);
	CHECK(result.parts[1].placeholder);
	CHECK(result.parts[1].text == "rule_id");
	CHECK(result.parts[2].text == " b {not one} ");
	CHECK(result.parts[3].text == "severity");

	parse_template("Line one\nx {{nope}} and {{ }}\n{{rule_id\n}}", TemplateKind::FINDING, result, faults);
	REQUIRE(faults.size() == 3);
	CHECK(faults[0].message() == "line 2, column 3: no placeholder is named 'nope'");
	CHECK(faults[1].message() == "line 2, column 16: ' ' is not a placeholder's name");
	CHECK(faults[2].message() == "line 3, column 1: '{{' has no '}}' on its line");
	// A faulty placeholder stays as literal text.
	CHECK(result.parts.size() == 1);
	CHECK(result.parts[0].text == "Line one\nx {{nope}} and {{ }}\n{{rule_id\n}}");
}

TEST_CASE("each kind of template takes its own placeholders, and a rewrite's a finding's too") {
	ParsedTemplate result;
	std::vector<TemplateFault> faults;
	const std::string text = "{{rule_id}}\n{{steps}} {{cut_notice}}";
	parse_template(text, TemplateKind::FINDING, result, faults);
	REQUIRE(faults.size() == 1);
	CHECK(faults[0].message() == "line 2, column 1: only a rewrite's template may name 'steps'");
	faults.clear();
	parse_template(text, TemplateKind::REWRITE, result, faults);
	CHECK(faults.empty());
	REQUIRE(result.parts.size() == 5);
	CHECK(result.parts[2].placeholder);
	CHECK(result.parts[2].text == "steps");

	for (const std::string_view name : gubbins::guide::REWRITE_PLACEHOLDERS) {
		CHECK_FALSE(gubbins::guide::is_placeholder(name, TemplateKind::FINDING)); // so no name is in both lists
		CHECK(gubbins::guide::is_placeholder(name, TemplateKind::REWRITE));
	}
	CHECK_FALSE(gubbins::guide::is_placeholder("nope", TemplateKind::REWRITE));
}

TEST_CASE("a prompt under its cap is filled whole, with no gap where a block is empty") {
	const std::vector<PromptBlock> filled = blocks();
	const std::vector<std::string> order{ "links", "causes", "measurements" };
	const BuiltPrompt built = build_prompt(parsed(TEMPLATE), filled, order, 100'000, Redactor(), wording());
	CHECK(built.cut.empty());
	CHECK_FALSE(built.truncated);
	CHECK(built.text.starts_with("# Fix GPU-EXAMPLE-001\n\n## Measured\n\n| Row | Value |"));
	CHECK(built.text.find("## Scene\n\n## Causes") != std::string::npos);
	CHECK(built.text.find("\n\n\n") == std::string::npos);
	CHECK(built.text.ends_with("Done when GPU-EXAMPLE-001 stays quiet.\n"));
	CHECK(built.characters == character_count(built.text));
	CHECK(built.tokens == token_estimate(built.characters));
}

TEST_CASE("over its cap, blocks are cut whole in the template's order until it fits, and the prompt names them") {
	const std::vector<PromptBlock> filled = blocks();
	const std::vector<std::string> order{ "scene", "links", "causes", "measurements" };
	const BuiltPrompt whole = build_prompt(parsed(TEMPLATE), filled, order, 100'000, Redactor(), wording());
	// A cap the links and causes must go to meet, but the table need not.
	const std::size_t cap = whole.characters - 30;
	const BuiltPrompt built = build_prompt(parsed(TEMPLATE), filled, order, cap, Redactor(), wording());
	CHECK(built.characters <= cap);
	CHECK_FALSE(built.truncated);
	// The empty scene block is never "cut"; the links go first, then the causes.
	CHECK(built.cut == std::vector<std::string>{ "links", "causes" });
	CHECK(built.text.find("Cut: documentation links, likely causes.") != std::string::npos);
	CHECK(built.text.find("## Links\n\n(cut)") != std::string::npos);
	// The table is whole: every row is there.
	CHECK(built.text.find(table(20)) != std::string::npos);

	// A cap below the table's own length cuts the table whole, never a row of it.
	const BuiltPrompt small = build_prompt(parsed(TEMPLATE), filled, order, 250, Redactor(), wording());
	CHECK(small.characters <= 250);
	CHECK(small.cut == std::vector<std::string>{ "links", "causes", "measurements" });
	CHECK(small.text.find("| row") == std::string::npos);
}

TEST_CASE("still over its cap with every cuttable block cut, a prompt is cut short where a block starts") {
	const std::vector<PromptBlock> filled = blocks();
	const std::vector<std::string> order{ "links" };
	const BuiltPrompt built = build_prompt(parsed(TEMPLATE), filled, order, 120, Redactor(), wording());
	CHECK(built.truncated);
	CHECK(built.characters <= 120);
	CHECK(built.text.ends_with("\n(cut short)\n"));
}

TEST_CASE("a prompt cut short is cut where a block starts, never inside a table, a list or a code block") {
	const std::vector<PromptBlock> filled = blocks();
	const ParsedTemplate measured = parsed(TEMPLATE);
	// Nothing cuttable: the cap falls in the middle of the table, which is kept whole or left out.
	const std::string whole = build_prompt(measured, filled, {}, 100'000, Redactor(), wording()).text;
	const std::size_t table_start = whole.find("| Row");
	REQUIRE(table_start != std::string::npos);
	const std::size_t ending = character_count("(cut short)") + 1;
	const std::size_t mid_table = table_start + table(20).size() / 2 + ending;
	const BuiltPrompt cut_table = build_prompt(measured, filled, {}, mid_table, Redactor(), wording());
	CHECK(cut_table.truncated);
	CHECK(cut_table.characters <= mid_table);
	CHECK(cut_table.text == whole.substr(0, table_start) + "(cut short)\n");

	// A loose list (its items apart by blank lines) and a fenced code block with a blank line in it.
	const std::vector<PromptBlock> loose{ PromptBlock{ "causes", "likely causes", "- one\n\n- two\n\n- three\n" } };
	const ParsedTemplate listed =
			parsed("Intro.\n\n{{causes}}\n\n```\ncode one\n\ncode two\n```\n\nEnd, after the code block.\n");
	const std::string all = build_prompt(listed, loose, {}, 100'000, Redactor(), wording()).text;
	const auto cap_at = [&all, ending](std::string_view marker) { return all.find(marker) + ending; };
	CHECK(build_prompt(listed, loose, {}, cap_at("- three"), Redactor(), wording()).text == "Intro.\n\n(cut short)\n");
	CHECK(build_prompt(listed, loose, {}, cap_at("code two"), Redactor(), wording()).text ==
			"Intro.\n\n- one\n\n- two\n\n- three\n\n(cut short)\n");
	CHECK(build_prompt(listed, loose, {}, cap_at("End,"), Redactor(), wording()).text ==
			all.substr(0, all.find("End,")) + "(cut short)\n");

	// A cap too small for even the words that say so holds as much of them as fits.
	const BuiltPrompt tiny = build_prompt(listed, loose, {}, 5, Redactor(), wording());
	CHECK(tiny.truncated);
	CHECK(tiny.text == "(cut ");
}

TEST_CASE("no secret of a block leaves a prompt, and none hides the next block") {
	SecretTexts texts;
	for (int round = 0; round < SecretTexts::ROUNDS / 10; ++round) {
		const std::vector<PromptBlock> filled{ PromptBlock{ "causes", "", texts.next() }, PromptBlock{ "rule_id", "", "TEST-001" } };
		const BuiltPrompt built = build_prompt(parsed("A {{causes}}\nfor {{rule_id}}.\n"), filled, {}, 100'000, Redactor(), wording());
		REQUIRE_MESSAGE(!SecretTexts::shows(built.text), built.text);
		REQUIRE(built.text.ends_with("\nfor TEST-001.\n"));
	}
}

TEST_CASE("the redactor runs on every part of a prompt, and its counts are the prompt's") {
	RedactionInputs inputs;
	inputs.project_dir = "/" + std::string("work") + "/sample";
	inputs.user_names = { "zorbled" };
	const std::vector<PromptBlock> filled{ PromptBlock{ "rule_id", "", "TEST-001" } };
	const BuiltPrompt built = build_prompt(parsed("Seen by zorbled in /work/sample/a.tscn for {{rule_id}}.\n"), filled,
			{}, 1000, Redactor(inputs), wording());
	CHECK(built.text == "Seen by <user> in res://a.tscn for TEST-001.\n");
	CHECK(built.redactions[static_cast<std::size_t>(RedactionKind::USER_NAME)] == 1);
	CHECK(built.redactions[static_cast<std::size_t>(RedactionKind::PROJECT_PATH)] == 1);
}

TEST_CASE("a prompt's length is in characters, and its tokens are a quarter of them rounded up") {
	CHECK(character_count("abc") == 3);
	CHECK(character_count("caf\xC3\xA9 \xE2\x80\x94 \xF0\x9F\x8E\xAE") == 8);
	CHECK(token_estimate(0) == 0);
	CHECK(token_estimate(1) == 1);
	CHECK(token_estimate(4) == 1);
	CHECK(token_estimate(5) == 2);
	CHECK(token_estimate(12'000) == 3'000);
}
