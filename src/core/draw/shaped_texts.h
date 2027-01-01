#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/glyph_set.h"
#include "core/draw/text_cut.h"
#include "core/draw/text_style.h"
#include "core/logic/recent_map.h"

namespace gubbins::draw {

/// One glyph to draw: its texture, its rect from the text's origin (the top left of its line, not yet snapped to whole
/// pixels) and in its texture, and whether it keeps its own colours.
struct GlyphQuad {
	godot::RID texture;
	godot::Vector2 at;
	godot::Vector2 size;
	godot::Rect2 source;
	bool coloured = false;
};

/// A text as the text server shaped it: its glyphs, or, where one of them cannot be drawn as a quad, the line that the text
/// server draws.
struct ShapedText {
	float width = 0.0f;
	std::vector<GlyphQuad> glyphs;
	/// Null where `glyphs` holds the whole text.
	godot::Ref<godot::TextLine> line;
};

/// The texts of a view, each shaped and fitted once. Shaping is the dearest thing that a board does, and the rows of a tab
/// are made again each time the tab is opened, so what one opening shaped is kept for the next. A text that nobody asks for
/// goes after some hundred others (`logic::RecentMap`), so a value that changes all the time never fills it.
///
/// A text is kept for one revision of its style, so a new font or size never gets the glyphs of the old one. What it returns
/// stays valid until some hundred further texts were asked for.
class ShapedTexts {
public:
	/// `text` shaped in `style`.
	const ShapedText &shape(const godot::String &text, const TextStyle &style);
	/// Whether it holds `text` in `style`, so that `shape` takes no time.
	bool holds(const godot::String &text, const TextStyle &style);
	/// `text`, or as much of it as fits `width` with an ellipsis at the cut, which is at its end `end`.
	const godot::String &cut(const godot::String &text, const TextStyle &style, float width, Cut end);
	/// `text` in at most `most` lines that fit `width` (`wrap_to_width`).
	const std::vector<godot::String> &wrap(const godot::String &text, const TextStyle &style, float width, std::size_t most);

	/// Does one step of the work that `cut` and then `shape` would do for `text`. Whether nothing is left to do, so that a
	/// view can spread the work over several frames and then shows the text at no cost.
	bool prepare(const godot::String &text, const TextStyle &style, float width, Cut end);
	/// The same for the lines of `wrap`.
	bool prepare_wrapped(const godot::String &text, const TextStyle &style, float width, std::size_t most);

private:
	/// Shapes the first of `texts` that it does not hold. Whether it held them all.
	bool prepare_each(const std::vector<godot::String> &texts, const TextStyle &style);

	/// The most texts of a generation: more than all tabs of the shipped layout show.
	static constexpr std::size_t KEPT = 512;
	/// The same for the glyphs, each of which many texts have.
	static constexpr std::size_t KEPT_GLYPHS = 1024;

	struct TextKey {
		godot::String text;
		std::uint64_t style = 0;

		bool operator==(const TextKey &) const = default;
	};
	/// How a text was made to fit: wrapped to at most `lines` lines, or cut at its end `end` where that is 0.
	struct FitKey {
		TextKey text;
		float width = 0.0f;
		Cut end = Cut::END;
		std::size_t lines = 0;

		bool operator==(const FitKey &) const = default;
	};
	struct GlyphKey {
		std::uint64_t style = 0;
		godot::RID font;
		std::int32_t size = 0;
		std::int64_t index = 0;

		bool operator==(const GlyphKey &) const = default;
	};
	static FitKey fit_key(const godot::String &text, const TextStyle &style, float width, Cut end, std::size_t lines) {
		return { { text, style.revision }, width, end, lines };
	}
	struct KeyHash {
		std::size_t operator()(const TextKey &key) const;
		std::size_t operator()(const FitKey &key) const;
		std::size_t operator()(const GlyphKey &key) const;
	};

	/// The image of a glyph, or nothing for one that cannot be drawn as a quad.
	const std::optional<GlyphImage> &glyph(const godot::Ref<godot::TextServer> &server, const GlyphKey &key);
	/// Puts the glyphs of `line` into `quads`. False when one of them cannot be drawn as a quad.
	bool place_glyphs(const godot::TextLine &line, std::uint64_t style, std::vector<GlyphQuad> &quads);

	GlyphPages pages_;
	logic::RecentMap<GlyphKey, std::optional<GlyphImage>, KeyHash> glyphs_{ KEPT_GLYPHS };
	logic::RecentMap<TextKey, ShapedText, KeyHash> texts_{ KEPT };
	logic::RecentMap<FitKey, std::vector<godot::String>, KeyHash> fits_{ KEPT };
};

} // namespace gubbins::draw
