#include "core/draw/text_cut.h"

#include <algorithm>
#include <cstdint>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/text_paragraph.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace gubbins::draw {

namespace {

const char32_t *const ELLIPSIS = U"\u2026";

} // namespace

float text_width(const godot::String &text, const TextStyle &style) {
	return style.font.is_null() ? 0.0f : static_cast<float>(style.font->get_string_size(text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, style.size).x);
}

godot::String cut_to_width(const godot::String &text, const TextStyle &style, float width, Cut cut) {
	if (style.font.is_null() || text_width(text, style) <= width) {
		return text;
	}
	const auto without = [&](int64_t count) {
		return cut == Cut::START ? godot::String(ELLIPSIS) + text.substr(count) :
								   text.substr(0, text.length() - count) + godot::String(ELLIPSIS);
	};
	// The fewest characters cut that make it fit.
	int64_t low = 1;
	int64_t high = text.length();
	while (low < high) {
		const int64_t middle = (low + high) / 2;
		if (text_width(without(middle), style) <= width) {
			high = middle;
		} else {
			low = middle + 1;
		}
	}
	return without(low);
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
