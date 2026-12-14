#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/logic/value_format.h"

namespace gubbins::draw {

/// The glyphs of every character a value's text can hold (`logic::FORMAT_ALPHABET`) in one font at one size, looked up
/// once with their place in the font's glyph texture, so a view draws a changed value as one textured rect a character,
/// sent straight to the rendering server, with no shaping and no text server call. On CI runners shaping a value took
/// 10 to 200 us, and drawing it glyph by glyph through the text server 40 to 60 us (6 to 8 us a glyph, for its cache
/// lookups); a rect a glyph is the cost of the rendering server's own command.
///
/// Values are digits, separators and short unit names, which no font kerns or joins in a way a reader notices, so
/// drawing them glyph by glyph shows them as shaping would. A font (and none of its fallbacks) that lacks one of the
/// characters leaves the set incomplete, and a view then shapes its values as before; so does a multichannel signed
/// distance field font, whose glyphs need the text server's own drawing. The glyphs are taken at the font's own
/// oversampling and whole-pixel positions, as the text server draws text that is not subpixel-positioned.
///
/// The texture rects stay valid while the font keeps its glyph cache; a view rebuilds its set whenever its font or
/// size changes (`TextStyle::set`).
class GlyphSet {
public:
	/// Looks up every character in `font` (then its fallbacks) at `size`. An invalid font leaves the set incomplete.
	void build(const godot::Ref<godot::Font> &font, std::int32_t size);
	/// True when every character of the alphabet has a glyph.
	bool complete() const { return complete_; }
	/// The width of `text` (characters of the alphabet only) drawn by `draw`.
	float width(std::string_view text) const;
	/// Draws `text` into `canvas` with its left end at x `x` and the top of its line at y 0.
	void draw(const godot::RID &canvas, std::string_view text, float x, const godot::Color &colour) const;

private:
	struct Glyph {
		godot::RID texture; ///< Empty for a glyph with nothing to draw (a space).
		godot::Rect2 source; ///< Its rect in the texture, in pixels.
		godot::Vector2 offset; ///< From the pen on the baseline to the rect's top left.
		godot::Vector2 size;
		float advance = 0.0f;
	};
	/// The glyph of `character`; one outside the alphabet has none (no advance, nothing drawn).
	const Glyph &glyph_of(char character) const;

	std::array<Glyph, logic::FORMAT_ALPHABET.size()> glyphs_{};
	// Each byte's place in the alphabet, or NONE, so a lookup is one index.
	static constexpr std::uint8_t NONE = 0xFF;
	std::array<std::uint8_t, 256> place_{};
	float ascent_ = 0.0f;
	bool complete_ = false;
};

} // namespace gubbins::draw
