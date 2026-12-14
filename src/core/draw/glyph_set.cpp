#include "core/draw/glyph_set.h"

#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace gubbins::draw {

void GlyphSet::build(const godot::Ref<godot::Font> &font, std::int32_t size) {
	complete_ = false;
	place_.fill(NONE);
	glyphs_.fill(Glyph{});
	size_ = size;
	if (font.is_null()) {
		return;
	}
	const godot::Ref<godot::TextServer> server = godot::TextServerManager::get_singleton()->get_primary_interface();
	const godot::TypedArray<godot::RID> fonts = font->get_rids();
	ascent_ = font->get_ascent(size);
	bool every = true;
	for (std::size_t place = 0; place < logic::FORMAT_ALPHABET.size(); ++place) {
		const char character = logic::FORMAT_ALPHABET[place];
		place_[static_cast<unsigned char>(character)] = static_cast<std::uint8_t>(place);
		bool found = false;
		for (int64_t candidate = 0; candidate < fonts.size() && !found; ++candidate) {
			const godot::RID rid = fonts[candidate];
			if (!server->font_has_char(rid, character)) {
				continue;
			}
			Glyph &glyph = glyphs_[place];
			glyph.font = rid;
			glyph.index = server->font_get_glyph_index(rid, size, character, 0);
			glyph.advance = server->font_get_glyph_advance(rid, size, glyph.index).x;
			found = true;
		}
		every = every && found;
	}
	complete_ = every;
}

const GlyphSet::Glyph &GlyphSet::glyph_of(char character) const {
	// A character outside the alphabet (never written by `logic::format`, which its test pins) draws nothing.
	static const Glyph nothing{};
	const std::uint8_t place = place_[static_cast<unsigned char>(character)];
	return place == NONE ? nothing : glyphs_[place];
}

float GlyphSet::width(std::string_view text) const {
	float total = 0.0f;
	for (const char character : text) {
		total += glyph_of(character).advance;
	}
	return total;
}

void GlyphSet::draw(const godot::RID &canvas, std::string_view text, float x, const godot::Color &colour) const {
	const godot::Ref<godot::TextServer> server = godot::TextServerManager::get_singleton()->get_primary_interface();
	godot::Vector2 pen(x, ascent_);
	for (const char character : text) {
		const Glyph &glyph = glyph_of(character);
		server->font_draw_glyph(glyph.font, canvas, size_, pen, glyph.index, colour);
		pen.x += glyph.advance;
	}
}

} // namespace gubbins::draw
