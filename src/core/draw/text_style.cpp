#include "core/draw/text_style.h"

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace gubbins::draw {

namespace {

/// A revision no style has had: every style's revisions come from one count, so a cell never takes one style's for
/// another's.
std::uint64_t next_style_revision() {
	static std::uint64_t last = 0;
	return ++last;
}

} // namespace

void TextStyle::set(const godot::Ref<godot::Font> &next_font, std::int32_t next_size) {
	font = next_font;
	size = next_size;
	glyphs.clear();
	revision = next_style_revision();
}

void TextStyle::set_figures(const godot::Ref<godot::Font> &next_font, std::int32_t next_size,
		const godot::Ref<godot::Font> &unit_font, float unit_gap) {
	font = next_font;
	size = next_size;
	glyphs.build(font, unit_font, size, unit_gap);
	revision = next_style_revision();
}

float TextStyle::line_height() const {
	return font.is_valid() ? static_cast<float>(font->get_height(size)) : 0.0f;
}

float TextStyle::value_width(std::string_view text) const {
	if (glyphs.complete()) {
		return glyphs.width(text);
	}
	if (font.is_null()) {
		return 0.0f;
	}
	const godot::String shown = godot::String::utf8(text.data(), static_cast<int64_t>(text.size()));
	return static_cast<float>(font->get_string_size(shown, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, size).x);
}

} // namespace gubbins::draw
