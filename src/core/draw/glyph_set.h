#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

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

/// The one lookup of a glyph's image: glyph `index` of the font `font` at `size`, rendered into the font's glyph cache
/// at the font's own oversampling (or the text server's), and read back as a texture rect, scaled to the font's pixels.
/// Answers false when the glyph cannot be drawn as a plain textured quad: a multichannel signed distance field or
/// subpixel (LCD) font, whose glyphs need the text server's own drawing, or a glyph with an image but no texture.
bool look_up_glyph(const godot::Ref<godot::TextServer> &server, const godot::RID &font, std::int32_t size,
		std::int64_t index, GlyphImage &out);

/// The glyphs of every character a value's text can hold (`logic::FORMAT_ALPHABET`) in one font at one size, looked up
/// once (`look_up_glyph`), so a view writes a changed value as one quad a character into its glyph batch, with no
/// shaping and no text server call.
///
/// Values are digits, separators and short unit names, which no font kerns or joins in a way a reader notices, so
/// drawing them glyph by glyph shows them as shaping would. A font (and none of its fallbacks) that lacks one of the
/// characters leaves the set incomplete, and a view then shapes its values as before; so does a glyph the lookup
/// refuses. The glyphs are placed at whole-pixel positions, as the text server draws text that is not
/// subpixel-positioned.
///
/// The texture rects stay valid while the font keeps its glyph cache; a view rebuilds its set whenever its font or
/// size changes (`TextStyle::set`).
class GlyphSet {
public:
	/// Looks up every character in `font` (then its fallbacks) at `size`. An invalid font leaves the set incomplete.
	void build(const godot::Ref<godot::Font> &font, std::int32_t size);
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
