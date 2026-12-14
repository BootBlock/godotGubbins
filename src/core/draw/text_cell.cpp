#include "core/draw/text_cell.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include <godot_cpp/classes/rendering_server.hpp>

namespace gubbins::draw {

void TextStyle::set(const godot::Ref<godot::Font> &next_font, std::int32_t next_size) {
	font = next_font;
	size = next_size;
	glyphs.build(font, size);
	++revision;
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

void TextCell::create(const godot::RID &parent) {
	item_.create(parent);
	key_ = NOTHING;
	shaped_ = false;
}

void TextCell::reset() {
	item_.reset();
	line_.unref();
	key_ = NOTHING;
	text_ = godot::String();
	glyph_length_ = 0;
	by_glyphs_ = false;
	width_ = 0.0f;
	shaped_ = false;
}

bool TextCell::show_value(double value, logic::ValueUnit unit, std::int32_t precision, const godot::Color &colour,
		const TextStyle &style, float right) {
	const std::int64_t key = logic::quantise(value, unit, precision);
	const bool restyled = !shaped_ || style.revision != style_revision_;
	if (key == key_ && !restyled) {
		if (colour != colour_ || right - width_ != x_) {
			record(colour, right - width_, style);
		}
		return false;
	}
	std::array<char, logic::MAX_FORMATTED> written{};
	const std::size_t length = logic::format(key, unit, precision, written.data(), written.size());
	key_ = key;
	if (style.glyphs.complete()) {
		std::copy_n(written.data(), length, glyph_text_.data());
		glyph_length_ = length;
		width_ = style.glyphs.width(std::string_view(glyph_text_.data(), glyph_length_));
		text_ = godot::String();
		by_glyphs_ = true;
		style_revision_ = style.revision;
		shaped_ = true;
	} else {
		shape(godot::String::utf8(written.data(), static_cast<int64_t>(length)), style);
	}
	record(colour, right - width_, style);
	return true;
}

bool TextCell::show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style) {
	const bool reshape = !shaped_ || by_glyphs_ || style.revision != style_revision_ || text != text_;
	if (reshape) {
		key_ = NOTHING;
		shape(text, style);
	}
	if (reshape || colour != colour_ || x_ != 0.0f) {
		record(colour, 0.0f, style);
	}
	return reshape;
}

void TextCell::shape(const godot::String &text, const TextStyle &style) {
	if (line_.is_null()) {
		line_.instantiate();
	}
	line_->clear();
	line_->add_string(text, style.font, style.size);
	text_ = text;
	by_glyphs_ = false;
	width_ = line_->get_line_width();
	style_revision_ = style.revision;
	shaped_ = true;
}

void TextCell::record(const godot::Color &colour, float x, const TextStyle &style) {
	colour_ = colour;
	x_ = x;
	if (!item_.exists()) {
		return;
	}
	godot::RenderingServer::get_singleton()->canvas_item_clear(item_.rid());
	if (by_glyphs_) {
		style.glyphs.draw(item_.rid(), std::string_view(glyph_text_.data(), glyph_length_), x, colour);
	} else {
		line_->draw(item_.rid(), godot::Vector2(x, 0.0f), colour);
	}
}

} // namespace gubbins::draw
