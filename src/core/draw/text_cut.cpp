#include "core/draw/text_cut.h"

#include <cstdint>

#include <godot_cpp/classes/font.hpp>

namespace gubbins::draw {

namespace {

const char32_t *const ELLIPSIS = U"\u2026";

float width_of(const godot::String &text, const TextStyle &style) {
	return static_cast<float>(
			style.font->get_string_size(text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, style.size).x);
}

} // namespace

godot::String cut_to_width(const godot::String &text, const TextStyle &style, float width, Cut cut) {
	if (style.font.is_null() || width_of(text, style) <= width) {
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
		if (width_of(without(middle), style) <= width) {
			high = middle;
		} else {
			low = middle + 1;
		}
	}
	return without(low);
}

} // namespace gubbins::draw
