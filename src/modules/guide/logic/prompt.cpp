#include "modules/guide/logic/prompt.h"

#include <algorithm>
#include <string>

namespace gubbins::guide {

namespace {

constexpr std::string_view OPEN = "{{";
constexpr std::string_view CLOSE = "}}";
constexpr std::size_t NO_BLOCK = static_cast<std::size_t>(-1);

bool is_one_of(std::span<const std::string_view> names, std::string_view name) {
	return std::find(names.begin(), names.end(), name) != names.end();
}

bool in_name(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

bool is_blank(std::string_view line) {
	return std::all_of(line.begin(), line.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r'; });
}

/// `text` with no blank line at its start or end, no run of blank lines (each run becomes one empty line), and one
/// line break at its end: placeholders left empty leave no gap.
std::string tidied(std::string_view text) {
	std::string out;
	out.reserve(text.size() + 1);
	bool blank_pending = false;
	std::size_t start = 0;
	while (start <= text.size()) {
		std::size_t end = text.find('\n', start);
		if (end == std::string_view::npos) {
			end = text.size();
		}
		const std::string_view line = text.substr(start, end - start);
		if (is_blank(line)) {
			blank_pending = !out.empty();
		} else {
			if (blank_pending) {
				out += '\n';
				blank_pending = false;
			}
			out += line;
			out += '\n';
		}
		start = end + 1;
	}
	return out;
}

/// The byte offset of the code point `count` places into the UTF-8 `text`, or its size when it has fewer.
std::size_t offset_of_character(std::string_view text, std::size_t count) {
	std::size_t seen = 0;
	for (std::size_t at = 0; at < text.size(); ++at) {
		if ((static_cast<unsigned char>(text[at]) & 0xC0) != 0x80) {
			if (seen == count) {
				return at;
			}
			++seen;
		}
	}
	return text.size();
}

/// Whether `line` starts a Markdown list item: `-`, `*` or `+`, or a number and `.` or `)`, then a space.
bool is_list_item(std::string_view line) {
	if (line.size() >= 2 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ') {
		return true;
	}
	std::size_t at = 0;
	while (at < line.size() && line[at] >= '0' && line[at] <= '9') {
		++at;
	}
	return at > 0 && at + 1 < line.size() && (line[at] == '.' || line[at] == ')') && line[at + 1] == ' ';
}

/// Whether `line` opens or closes a fenced code block.
bool is_fence(std::string_view line) {
	return line.starts_with("```") || line.starts_with("~~~");
}

/// The byte offset, at most `limit`, of the start of the last Markdown block of the tidied `text` that starts there,
/// or 0 for none. A block starts at a line after a blank line, outside a fenced code block, unless that line is a list
/// item or indented and goes on with the list or the indented block before it. A table holds no blank line, so it is
/// one block, as a tight list is.
std::size_t last_block_start(std::string_view text, std::size_t limit) {
	std::size_t found = 0;
	bool in_fence = false;
	bool in_list = false;
	bool last_indented = false;
	bool after_blank = false;
	for (std::size_t start = 0; start < text.size() && start <= limit;) {
		std::size_t end = text.find('\n', start);
		if (end == std::string_view::npos) {
			end = text.size();
		}
		const std::string_view line = text.substr(start, end - start);
		if (line.empty()) {
			after_blank = true;
		} else if (in_fence) {
			in_fence = !is_fence(line);
			after_blank = false;
		} else {
			const bool item = is_list_item(line);
			const bool indented = line[0] == ' ' || line[0] == '\t';
			if (after_blank && !((item || indented) && (in_list || last_indented))) {
				found = start;
				in_list = false;
			}
			in_list = in_list || item;
			last_indented = indented;
			in_fence = is_fence(line);
			after_blank = false;
		}
		start = end + 1;
	}
	return found;
}

} // namespace

bool is_placeholder(std::string_view name, TemplateKind kind) {
	return is_one_of(FINDING_PLACEHOLDERS, name) ||
			(kind == TemplateKind::REWRITE && is_one_of(REWRITE_PLACEHOLDERS, name));
}

std::string TemplateFault::message() const {
	return "line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + reason;
}

void parse_template(
		std::string_view text, TemplateKind kind, ParsedTemplate &parsed, std::vector<TemplateFault> &faults) {
	parsed.parts.clear();
	std::string literal;
	std::size_t line = 1;
	std::size_t line_start = 0;
	std::size_t at = 0;
	const auto flush = [&parsed, &literal]() {
		if (!literal.empty()) {
			parsed.parts.push_back(TemplatePart{ false, std::move(literal) });
			literal.clear();
		}
	};
	while (at < text.size()) {
		if (!text.substr(at).starts_with(OPEN)) {
			if (text[at] == '\n') {
				++line;
				line_start = at + 1;
			}
			literal += text[at];
			++at;
			continue;
		}
		const std::size_t column = at - line_start + 1;
		const std::size_t close = text.find(CLOSE, at + OPEN.size());
		const std::size_t line_end = text.find('\n', at);
		if (close == std::string_view::npos || (line_end != std::string_view::npos && line_end < close)) {
			faults.push_back(TemplateFault{ line, column, "'{{' has no '}}' on its line" });
			literal += OPEN;
			at += OPEN.size();
			continue;
		}
		const std::string_view name = text.substr(at + OPEN.size(), close - at - OPEN.size());
		const std::size_t end = close + CLOSE.size();
		if (name.empty() || !std::all_of(name.begin(), name.end(), in_name)) {
			faults.push_back(TemplateFault{ line, column, "'" + std::string(name) + "' is not a placeholder's name" });
		} else if (!is_placeholder(name, kind)) {
			faults.push_back(TemplateFault{ line, column,
					is_one_of(REWRITE_PLACEHOLDERS, name) ?
							"only a rewrite's template may name '" + std::string(name) + "'" :
							"no placeholder is named '" + std::string(name) + "'" });
		} else {
			flush();
			parsed.parts.push_back(TemplatePart{ true, std::string(name) });
			at = end;
			continue;
		}
		literal += text.substr(at, end - at);
		at = end;
	}
	flush();
}

std::size_t character_count(std::string_view text) {
	return static_cast<std::size_t>(std::count_if(text.begin(), text.end(),
			[](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

std::size_t token_estimate(std::size_t characters) {
	return (characters + 3) / 4;
}

BuiltPrompt build_prompt(const ParsedTemplate &parsed, std::span<const PromptBlock> blocks,
		std::span<const std::string> cut_order, std::size_t max_characters, const logic::Redactor &redactor,
		const PromptWording &wording) {
	// Each placeholder's block, looked up once.
	const auto block_named = [&blocks](std::string_view name) {
		for (std::size_t index = 0; index < blocks.size(); ++index) {
			if (blocks[index].name == name) {
				return index;
			}
		}
		return NO_BLOCK;
	};
	std::vector<std::size_t> part_blocks(parsed.parts.size(), NO_BLOCK);
	for (std::size_t index = 0; index < parsed.parts.size(); ++index) {
		if (parsed.parts[index].placeholder) {
			part_blocks[index] = block_named(parsed.parts[index].text);
		}
	}

	std::vector<bool> cut(blocks.size(), false);
	BuiltPrompt built;
	std::string labels;
	std::size_t next = 0;
	logic::Redaction redaction;
	while (true) {
		const std::string notice = labels.empty() ? std::string() : wording.cut_notice + labels + ".";
		// Each block and each part of the template is an entry: no secret in one hides another.
		logic::TextEntries filled;
		for (std::size_t index = 0; index < parsed.parts.size(); ++index) {
			const TemplatePart &part = parsed.parts[index];
			if (!part.placeholder) {
				filled.add(part.text);
			} else if (part.text == CUT_NOTICE) {
				filled.add(notice);
			} else if (part_blocks[index] != NO_BLOCK) {
				filled.add(cut[part_blocks[index]] ? wording.cut_block : blocks[part_blocks[index]].text);
			}
		}
		redaction = redactor.redact_each(filled);
		redaction.text = tidied(redaction.text);
		if (character_count(redaction.text) <= max_characters) {
			break;
		}
		std::size_t chosen = NO_BLOCK;
		while (chosen == NO_BLOCK && next < cut_order.size()) {
			const std::size_t index = block_named(cut_order[next++]);
			if (index != NO_BLOCK && !cut[index] && !blocks[index].text.empty()) {
				chosen = index;
			}
		}
		if (chosen == NO_BLOCK) {
			break;
		}
		cut[chosen] = true;
		built.cut.push_back(blocks[chosen].name);
		built.cut_labels.push_back(blocks[chosen].label);
		labels += (labels.empty() ? "" : ", ") + blocks[chosen].label;
	}

	built.redactions = redaction.counts;
	built.text = std::move(redaction.text);
	if (character_count(built.text) > max_characters) {
		// Cut short where a block starts, with room left for the words that say so and their line break, which stand
		// as a block of their own; a cap too small for even those holds as much of them as fits.
		const std::size_t ending = character_count(wording.truncated) + 1;
		if (ending > max_characters) {
			built.text = wording.truncated;
			built.text.resize(offset_of_character(built.text, max_characters));
		} else {
			built.text.resize(last_block_start(built.text, offset_of_character(built.text, max_characters - ending)));
			built.text += wording.truncated;
			built.text += '\n';
		}
		built.truncated = true;
	}
	built.characters = character_count(built.text);
	built.tokens = token_estimate(built.characters);
	return built;
}

} // namespace gubbins::guide
