#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <godot_cpp/variant/char_string.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/clock_format.h"
#include "core/logic/value_format.h"

namespace gubbins {

/// The UTF-8 bytes of `text`, for the engine-free logic.
inline std::string utf8_of(const godot::String &text) {
	const godot::CharString chars = text.utf8();
	return std::string(chars.get_data(), static_cast<std::size_t>(chars.length()));
}

/// The engine string of the UTF-8 `text`.
inline godot::String string_of(std::string_view text) {
	return godot::String::utf8(text.data(), static_cast<int64_t>(text.size()));
}

/// Each text of `list` as its UTF-8 bytes.
inline std::vector<std::string> strings_of(const godot::PackedStringArray &list) {
	std::vector<std::string> strings;
	strings.reserve(static_cast<std::size_t>(list.size()));
	for (const godot::String &item : list) {
		strings.push_back(utf8_of(item));
	}
	return strings;
}

/// `value` written as a view writes it in `unit` with `precision` decimal places (`logic::format`): "2.00 ms",
/// "1,200", and "---" for a value that is not a number. For text built once, never a frame's text (a board's cells
/// write their glyphs straight from the key).
inline godot::String value_text(double value, logic::ValueUnit unit, int precision) {
	std::array<char, logic::MAX_FORMATTED> text{};
	const std::size_t length =
			logic::format(logic::quantise(value, unit, precision), unit, precision, text.data(), text.size());
	return godot::String::utf8(text.data(), static_cast<int64_t>(length));
}

/// `usec`, a moment of the run (`Time.get_ticks_usec`), as a clock reading (`logic::format_clock`): "0:07.4",
/// "1:02:03.4", or "---" for a moment that has not come.
inline godot::String clock_text(int64_t usec) {
	std::array<char, logic::MAX_CLOCK_FORMATTED> text{};
	const std::size_t length = logic::format_clock(usec, text.data(), text.size());
	return godot::String::utf8(text.data(), static_cast<int64_t>(length));
}

} // namespace gubbins
