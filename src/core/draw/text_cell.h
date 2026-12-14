#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/glyph_set.h"
#include "core/logic/value_format.h"

namespace gubbins::draw {

/// The font a view writes in, with its value glyphs. `revision` moves whenever the font or its size changes, so a cell
/// written in an older one writes again once, and a cell in the current one never does.
struct TextStyle {
	godot::Ref<godot::Font> font;
	std::int32_t size = 16;
	std::uint64_t revision = 0;
	/// Built for `font` at `size` whenever they change (`set`).
	GlyphSet glyphs;

	/// Takes `font` at `size`, looks up their value glyphs, and moves the revision.
	void set(const godot::Ref<godot::Font> &next_font, std::int32_t next_size);
	/// The width of the value text `text` as a `TextCell` writes it in this style: from the glyphs when the style has
	/// them all, otherwise from the font (0 with no font).
	float value_width(std::string_view text) const;
};

/// One piece of text of a view, in a canvas item of its own: a value a row shows, or a label. It keeps what it shows
/// (a value's quantised key, or the text) and its colour, and writes its text and records its item only when one of
/// those changes, so a value that holds still costs a comparison and a value that changes re-records one small item and
/// nothing else. A value is drawn from the style's looked-up glyphs (no shaping) when the style has them all; a label,
/// or a value in a font that lacks one, is shaped once into a cached `TextLine`.
class TextCell {
public:
	/// Makes the cell's item under `parent`.
	void create(const godot::RID &parent);
	/// Frees the item and the shaped text, and forgets what it showed.
	void reset();

	/// Shows `value` in `unit` at `precision` digits, in `colour`, right-aligned to `right` (its item's own x). Returns
	/// true when it wrote new text.
	bool show_value(double value, logic::ValueUnit unit, std::int32_t precision, const godot::Color &colour,
			const TextStyle &style, float right);
	/// Shows `text` in `colour`, starting at x 0 of its item. Returns true when it shaped new text.
	bool show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style);

	/// Places the cell's item at `position` in its parent.
	void move_to(const godot::Vector2 &position) { item_.move_to(position); }
	void set_visible(bool visible) { item_.set_visible(visible); }

	/// The width of the text shown, in pixels (0 before the first show).
	float width() const { return width_; }

	const godot::RID &rid() const { return item_.rid(); }

private:
	/// Shapes `text` in `style`, unless it is what is shaped already.
	void shape(const godot::String &text, const TextStyle &style);
	/// Clears the item and draws the text written last in `colour` at x `x`.
	void record(const godot::Color &colour, float x, const TextStyle &style);

	static constexpr std::int64_t NOTHING = std::numeric_limits<std::int64_t>::min() + 1;

	CanvasItem item_;
	godot::Ref<godot::TextLine> line_;
	std::int64_t key_ = NOTHING;
	godot::String text_;
	// A value drawn from glyphs: its characters (from `logic::format`, so all in the alphabet).
	std::array<char, logic::MAX_FORMATTED> glyph_text_{};
	std::size_t glyph_length_ = 0;
	bool by_glyphs_ = false;
	float width_ = 0.0f;
	godot::Color colour_;
	float x_ = 0.0f;
	std::uint64_t style_revision_ = 0;
	bool shaped_ = false;
};

} // namespace gubbins::draw
