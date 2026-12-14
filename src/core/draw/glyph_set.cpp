#include "core/draw/glyph_set.h"

#include <cmath>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace gubbins::draw {

void GlyphSet::build(const godot::Ref<godot::Font> &font, std::int32_t size) {
	complete_ = false;
	place_.fill(NONE);
	glyphs_.fill(Glyph{});
	if (font.is_null()) {
		return;
	}
	const godot::Ref<godot::TextServer> server = godot::TextServerManager::get_singleton()->get_primary_interface();
	const godot::TypedArray<godot::RID> fonts = font->get_rids();
	ascent_ = font->get_ascent(size);
	const godot::Vector2i cache_size(size, 0);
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
			if (server->font_is_multichannel_signed_distance_field(rid)) {
				break;
			}
			// The cache holds glyphs at the font's oversampling (its own, or the text server's), in oversampled pixels.
			const double own = server->font_get_oversampling(rid);
			const double oversampling = own > 0.0 ? own : server->font_get_global_oversampling();
			const auto unscale = static_cast<float>(oversampling > 0.0 ? 1.0 / oversampling : 1.0);
			const int64_t index = server->font_get_glyph_index(rid, size, character, 0);
			server->font_render_glyph(rid, cache_size, index);
			Glyph &glyph = glyphs_[place];
			glyph.advance = server->font_get_glyph_advance(rid, size, index).x;
			glyph.size = server->font_get_glyph_size(rid, cache_size, index) * unscale;
			if (glyph.size.x > 0.0f && glyph.size.y > 0.0f) {
				glyph.texture = server->font_get_glyph_texture_rid(rid, cache_size, index);
				glyph.source = server->font_get_glyph_uv_rect(rid, cache_size, index);
				glyph.offset = server->font_get_glyph_offset(rid, cache_size, index) * unscale;
				if (!glyph.texture.is_valid()) {
					break;
				}
			}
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
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	godot::Vector2 pen(x, ascent_);
	for (const char character : text) {
		const Glyph &glyph = glyph_of(character);
		if (glyph.texture.is_valid()) {
			const godot::Vector2 corner(std::floor(pen.x + glyph.offset.x), std::floor(pen.y + glyph.offset.y));
			server->canvas_item_add_texture_rect_region(canvas, godot::Rect2(corner, glyph.size), glyph.texture,
					glyph.source, colour, false, false);
		}
		pen.x += glyph.advance;
	}
}

} // namespace gubbins::draw
