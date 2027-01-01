#include "core/draw/text_cut.h"

#include <algorithm>
#include <cstdint>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/text_paragraph.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace gubbins::draw {

namespace {

constexpr char32_t ELLIPSIS = U'\u2026';

float text_width(const godot::String &text, const TextStyle &style) {
	return static_cast<float>(style.font->get_string_size(text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, style.size).x);
}

/// How many characters of `text` must go for the rest to fit `width`, from the widths of the characters alone, which costs no
/// shaping. Kerning and joined letters can make it wrong by a few.
int64_t guess_cut(const godot::String &text, const TextStyle &style, float width, Cut cut) {
	const int64_t length = text.length();
	const auto width_of = [&style](char32_t character) { return static_cast<float>(style.font->get_char_size(character, style.size).x); };
	float taken = width_of(ELLIPSIS);
	int64_t kept = 0;
	while (kept < length - 1) {
		taken += width_of(text[cut == Cut::START ? length - 1 - kept : kept]);
		if (taken > width) {
			break;
		}
		++kept;
	}
	return length - kept;
}

} // namespace

godot::String cut_to_width(const godot::String &text, const TextStyle &style, float width, Cut cut) {
	if (style.font.is_null() || text_width(text, style) <= width) {
		return text;
	}
	const godot::String ellipsis = godot::String::chr(ELLIPSIS);
	const auto without = [&](int64_t count) {
		return cut == Cut::START ? ellipsis + text.substr(count) : text.substr(0, text.length() - count) + ellipsis;
	};
	const auto fits = [&](int64_t count) { return text_width(without(count), style) <= width; };
	// The fewest characters cut that make it fit, from the guess on.
	const int64_t length = text.length();
	int64_t count = guess_cut(text, style, width, cut);
	if (fits(count)) {
		while (count > 1 && fits(count - 1)) {
			--count;
		}
	} else {
		do {
			++count;
		} while (count < length && !fits(count));
	}
	return without(std::min(count, length));
}

std::vector<godot::String> wrap_to_width(const godot::String &text, const TextStyle &style, float width, std::size_t most) {
	if (style.font.is_null()) {
		return { text };
	}
	// The text server finds every line in one measurement of the whole text. It breaks a word only where the word alone is
	// wider than the line.
	godot::Ref<godot::TextParagraph> paragraph;
	paragraph.instantiate();
	paragraph->set_break_flags(godot::TextServer::BREAK_MANDATORY | godot::TextServer::BREAK_WORD_BOUND | godot::TextServer::BREAK_ADAPTIVE);
	paragraph->set_width(width);
	paragraph->add_string(text, style.font, style.size);
	const auto found = static_cast<std::size_t>(paragraph->get_line_count());
	std::vector<godot::String> lines;
	for (std::size_t index = 0; index < std::min(found, most); ++index) {
		const godot::Vector2i range = paragraph->get_line_range(static_cast<std::int32_t>(index));
		const bool cut = index + 1 == most && found > most;
		const godot::String line = text.substr(range.x, cut ? -1 : range.y - range.x).strip_edges();
		lines.push_back(cut ? cut_to_width(line, style, width, Cut::END) : line);
	}
	return lines;
}

} // namespace gubbins::draw
