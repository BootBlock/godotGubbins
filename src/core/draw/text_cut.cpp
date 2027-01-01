#include "core/draw/text_cut.h"

#include <cstdint>

#include <godot_cpp/classes/font.hpp>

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
	std::vector<godot::String> lines;
	godot::String rest = text;
	while (lines.size() + 1 < most && text_width(rest, style) > width) {
		// The last space before which the line fits. A word wider than the line is left to the cut.
		std::int64_t end = -1;
		for (std::int64_t space = rest.find(" "); space >= 0 && text_width(rest.substr(0, space), style) <= width;
				space = rest.find(" ", space + 1)) {
			end = space;
		}
		if (end <= 0) {
			break;
		}
		lines.push_back(rest.substr(0, end));
		rest = rest.substr(end + 1);
	}
	lines.push_back(cut_to_width(rest, style, width, Cut::END));
	return lines;
}

} // namespace gubbins::draw
