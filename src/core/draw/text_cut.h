#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/variant/string.hpp>

#include "core/draw/text_cell.h"

namespace gubbins::draw {

/// Which end of a text too long for its place is cut: a path's end tells passes apart, a sentence's start is read.
enum class Cut : std::uint8_t { START, END };

/// The width of `text` in `style`, 0 for a style with no font.
float text_width(const godot::String &text, const TextStyle &style);

/// `text`, or as much of it as fits `width` in `style` with an ellipsis at the cut. It measures the text, so a caller
/// keeps the answer until the text, the style or the width changes.
godot::String cut_to_width(const godot::String &text, const TextStyle &style, float width, Cut cut);

/// `text` in at most `most` lines that fit `width` in `style`, broken between words, and inside a word only where the word
/// alone is wider than a line. The last line is cut where the rest does not fit. It measures the text, so a caller keeps
/// the answer, as with `cut_to_width`.
std::vector<godot::String> wrap_to_width(const godot::String &text, const TextStyle &style, float width, std::size_t most);

} // namespace gubbins::draw
