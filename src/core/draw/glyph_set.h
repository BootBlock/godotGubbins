#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include "core/logic/value_format.h"

namespace gubbins::draw {

/// A glyph's image in its font's glyph cache, ready to draw as one textured quad.
struct GlyphImage {
	godot::RID texture; ///< Empty for a glyph with nothing to draw (a space).
	godot::Rect2 source; ///< Its rect in the texture, in pixels.
	godot::Vector2 offset; ///< From the pen on the baseline to the rect's top left.
	godot::Vector2 size;
	float advance = 0.0f;
	/// Whether it draws in colours of its own (a colour glyph), as the text server draws it: the text's alpha only.
	bool coloured = false;
};

/// Which pages of the fonts' glyph caches hold glyphs in colours of their own. The engine tells it only by a copy of the
/// whole page, and a page never changes it, so each page is asked for once.
class GlyphPages {
public:
	/// Whether the page `texture`, which holds glyph `index` of `font` at `cache_size`, is one of colours.
	bool is_coloured(const godot::Ref<godot::TextServer> &server, const godot::RID &font, const godot::Vector2i &cache_size,
			std::int64_t index, const godot::RID &texture);

private:
	struct Page {
		godot::RID texture;
		bool coloured = false;
	};
	/// More pages than the fonts of a view have. Past it, the list starts again, so the pages of old fonts go.
	static constexpr std::size_t MOST = 64;

	std::vector<Page> pages_;
};

/// The one lookup of a glyph's image: glyph `index` of the font `font` at `size`, rendered into the font's glyph cache
/// at the font's own oversampling (or the text server's), and read back as a texture rect, scaled to the font's pixels.
/// Answers false when the glyph cannot be drawn as a plain textured quad: a multichannel signed distance field or
/// subpixel (LCD) font, whose glyphs need the text server's own drawing, or a glyph with an image but no texture.
bool look_up_glyph(const godot::Ref<godot::TextServer> &server, const godot::RID &font, std::int32_t size,
		std::int64_t index, GlyphPages &pages, GlyphImage &out);

/// The character that parts a value's number from its unit in the text `logic::format` writes ("16.67 ms").
inline constexpr char UNIT_SEPARATOR = ' ';

/// Whether `character` belongs to a value's unit ("ms", "MiB", "%") rather than to its number.
constexpr bool is_unit_character(char character) {
	return character == '%' || (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z');
}

/// The glyphs of every character a value's text can hold (`logic::FORMAT_ALPHABET`) at one size, looked up once
/// (`look_up_glyph`), so a view writes a changed value as one quad a character into its glyph batch, with no shaping
/// and no text server call.
///
/// The number's characters come from the figure font and the unit's from the unit font (a view's label font, so a unit
/// reads quieter than its figure). Each is shaped once, on its own, through the text server with its font's OpenType
/// features, so a figure font that asks for tabular figures (`tnum`) gives its tabular digits: every digit then
/// advances the same width, and a right-aligned column of changing values holds still. The separator between the
/// number and the unit draws nothing and advances the unit gap.
///
/// Values are digits, separators and short unit names, which no font kerns or joins in a way a reader notices, so
/// drawing them glyph by glyph shows them as shaping would. A font (and none of its fallbacks) that lacks one of the
/// characters leaves the set incomplete, and a view then shapes its values as before; so does a glyph the lookup
/// refuses. The glyphs are placed at whole-pixel positions, as the text server draws text that is not
/// subpixel-positioned.
///
/// The texture rects stay valid while the fonts keep their glyph caches; a view rebuilds its set whenever a font or the
/// size changes (`TextStyle::set_figures`).
class GlyphSet {
public:
	/// Looks up the number's characters in `font` and the unit's in `unit_font` (`font` when null), each with its
	/// fallbacks, at `size`, the separator advancing `unit_gap` pixels. An invalid font leaves the set incomplete.
	void build(const godot::Ref<godot::Font> &font, const godot::Ref<godot::Font> &unit_font, std::int32_t size,
			float unit_gap);
	/// Empties the set (incomplete), for a style that shows no values from glyphs.
	void clear();
	/// True when every character of the alphabet has a glyph.
	bool complete() const { return complete_; }
	/// The width of `text` (characters of the alphabet only), as its glyphs advance.
	float width(std::string_view text) const;
	/// The glyph of `character`; one outside the alphabet has none (no advance, nothing drawn).
	const GlyphImage &glyph(char character) const;
	/// From the top of a line to its baseline.
	float ascent() const { return ascent_; }

private:
	std::array<GlyphImage, logic::FORMAT_ALPHABET.size()> glyphs_{};
	// Each byte's place in the alphabet, or NONE, so a lookup is one index.
	static constexpr std::uint8_t NONE = 0xFF;
	std::array<std::uint8_t, 256> place_{};
	float ascent_ = 0.0f;
	bool complete_ = false;
};

} // namespace gubbins::draw
