#include "core/draw/glyph_set.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace gubbins::draw {

bool look_up_glyph(const godot::Ref<godot::TextServer> &server, const godot::RID &font, std::int32_t size,
		std::int64_t index, GlyphImage &out) {
	if (server->font_is_multichannel_signed_distance_field(font) ||
			server->font_get_antialiasing(font) == godot::TextServer::FONT_ANTIALIASING_LCD) {
		return false;
	}
	// The cache holds glyphs at the font's oversampling (its own, or the text server's), in oversampled pixels.
	const double own = server->font_get_oversampling(font);
	const double oversampling = own > 0.0 ? own : server->font_get_global_oversampling();
	const auto unscale = static_cast<float>(oversampling > 0.0 ? 1.0 / oversampling : 1.0);
	const godot::Vector2i cache_size(size, 0);
	server->font_render_glyph(font, cache_size, index);
	out = GlyphImage{};
	out.advance = server->font_get_glyph_advance(font, size, index).x;
	out.size = server->font_get_glyph_size(font, cache_size, index) * unscale;
	if (out.size.x <= 0.0f || out.size.y <= 0.0f) {
		return true;
	}
	out.texture = server->font_get_glyph_texture_rid(font, cache_size, index);
	if (!out.texture.is_valid()) {
		return false;
	}
	out.source = server->font_get_glyph_uv_rect(font, cache_size, index);
	out.offset = server->font_get_glyph_offset(font, cache_size, index) * unscale;
	// The text server draws a glyph of a colour cache page in its own colours unless the font says otherwise.
	if (!server->font_is_modulate_color_glyphs(font)) {
		const godot::Ref<godot::Image> page =
				server->font_get_texture_image(font, cache_size, server->font_get_glyph_texture_idx(font, cache_size, index));
		out.coloured = page.is_valid() && page->get_format() == godot::Image::FORMAT_RGBA8;
	}
	return true;
}

void GlyphSet::build(const godot::Ref<godot::Font> &font, std::int32_t size) {
	complete_ = false;
	place_.fill(NONE);
	glyphs_.fill(GlyphImage{});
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
			if (!look_up_glyph(server, rid, size, server->font_get_glyph_index(rid, size, character, 0), glyphs_[place])) {
				break;
			}
			found = true;
		}
		every = every && found;
	}
	complete_ = every;
}

const GlyphImage &GlyphSet::glyph(char character) const {
	// A character outside the alphabet (never written by `logic::format`, which its test pins) draws nothing.
	static const GlyphImage nothing{};
	const std::uint8_t place = place_[static_cast<unsigned char>(character)];
	return place == NONE ? nothing : glyphs_[place];
}

float GlyphSet::width(std::string_view text) const {
	float total = 0.0f;
	for (const char character : text) {
		total += glyph(character).advance;
	}
	return total;
}

} // namespace gubbins::draw
