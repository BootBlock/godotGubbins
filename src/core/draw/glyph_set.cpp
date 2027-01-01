#include "core/draw/glyph_set.h"

#include <algorithm>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace gubbins::draw {

bool GlyphPages::is_coloured(const godot::Ref<godot::TextServer> &server, const godot::RID &font, const godot::Vector2i &cache_size,
		std::int64_t index, const godot::RID &texture) {
	const auto held = std::find_if(pages_.begin(), pages_.end(), [&texture](const Page &page) { return page.texture == texture; });
	if (held != pages_.end()) {
		return held->coloured;
	}
	if (pages_.size() == MOST) {
		pages_.clear();
	}
	const godot::Ref<godot::Image> image =
			server->font_get_texture_image(font, cache_size, server->font_get_glyph_texture_idx(font, cache_size, index));
	const bool coloured = image.is_valid() && image->get_format() == godot::Image::FORMAT_RGBA8;
	pages_.push_back({ texture, coloured });
	return coloured;
}

bool look_up_glyph(const godot::Ref<godot::TextServer> &server, const godot::RID &font, std::int32_t size,
		std::int64_t index, GlyphPages &pages, GlyphImage &out) {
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
	out.coloured = !server->font_is_modulate_color_glyphs(font) && pages.is_coloured(server, font, cache_size, index, out.texture);
	return true;
}

namespace {

/// Shapes `character` alone in `font` (and its fallbacks) at `size`, with the font's OpenType features, into
/// `shaped` (a shaped text kept for the purpose), and looks up the one glyph it shapes to. Shaping is what applies a
/// feature such as tabular figures, which the font's character map alone does not. Answers false when the character
/// shapes to anything but one drawable glyph of a font.
bool shape_glyph(const godot::Ref<godot::TextServer> &server, const godot::RID &shaped,
		const godot::Ref<godot::Font> &font, std::int32_t size, char character, GlyphPages &pages, GlyphImage &out) {
	server->shaped_text_clear(shaped);
	const godot::String text = godot::String::chr(static_cast<unsigned char>(character));
	if (!server->shaped_text_add_string(shaped, text, font->get_rids(), size, font->get_opentype_features()) ||
			!server->shaped_text_shape(shaped)) {
		return false;
	}
	const godot::TypedArray<godot::Dictionary> glyphs = server->shaped_text_get_glyphs(shaped);
	if (glyphs.size() != 1) {
		return false;
	}
	const godot::Dictionary glyph = glyphs[0];
	const godot::RID rid = glyph["font_rid"];
	if (!rid.is_valid() ||
			!look_up_glyph(server, rid, static_cast<std::int32_t>(static_cast<int64_t>(glyph["font_size"])),
					static_cast<int64_t>(glyph["index"]), pages, out)) {
		return false;
	}
	// The shaped advance: the feature's glyph's own, with any spacing the font adds.
	out.advance = static_cast<float>(glyph["advance"]);
	return true;
}

} // namespace

void GlyphSet::clear() {
	complete_ = false;
	place_.fill(NONE);
	glyphs_.fill(GlyphImage{});
	ascent_ = 0.0f;
}

void GlyphSet::build(const godot::Ref<godot::Font> &font, const godot::Ref<godot::Font> &unit_font, std::int32_t size,
		float unit_gap) {
	clear();
	if (font.is_null()) {
		return;
	}
	const godot::Ref<godot::Font> &units = unit_font.is_valid() ? unit_font : font;
	const godot::Ref<godot::TextServer> server = godot::TextServerManager::get_singleton()->get_primary_interface();
	ascent_ = font->get_ascent(size);
	// One shaped text for every character, freed once the set is built.
	const godot::RID shaped = server->create_shaped_text();
	GlyphPages pages;
	bool every = true;
	for (std::size_t place = 0; place < logic::FORMAT_ALPHABET.size(); ++place) {
		const char character = logic::FORMAT_ALPHABET[place];
		place_[static_cast<unsigned char>(character)] = static_cast<std::uint8_t>(place);
		if (character == UNIT_SEPARATOR) {
			// Nothing drawn: the gap between a number and its unit.
			glyphs_[place].advance = unit_gap;
			continue;
		}
		every = shape_glyph(server, shaped, is_unit_character(character) ? units : font, size, character, pages,
						glyphs_[place]) &&
				every;
	}
	server->free_rid(shaped);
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
