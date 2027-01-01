#pragma once

#include <cstdint>
#include <string_view>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>

#include "core/draw/glyph_set.h"

namespace gubbins::draw {

/// A font a view writes in at one size, with its value glyphs where it shows values. `revision` is new whenever the
/// font or its size changes (unique among every style), so a cell written in an older one writes again once, and a
/// cell in the current one never does.
struct TextStyle {
	godot::Ref<godot::Font> font;
	std::int32_t size = 16;
	std::uint64_t revision = 0;
	/// Built for `font` at `size` by `set_figures`; empty after `set`.
	GlyphSet glyphs;

	/// Takes `font` at `size` for text alone: no value glyphs, so a value shown in it is shaped.
	void set(const godot::Ref<godot::Font> &next_font, std::int32_t next_size);
	/// Takes `font` at `size` for values: looks up their glyphs, a unit's from `unit_font` after a gap of `unit_gap`
	/// pixels (`GlyphSet::build`).
	void set_figures(const godot::Ref<godot::Font> &next_font, std::int32_t next_size,
			const godot::Ref<godot::Font> &unit_font, float unit_gap);
	/// The width of the value text `text` as a `TextCell` writes it in this style: from the glyphs when the style has
	/// them all, otherwise from the font (0 with no font).
	float value_width(std::string_view text) const;
	/// The height of a line of it (0 with no font).
	float line_height() const;
};

} // namespace gubbins::draw
