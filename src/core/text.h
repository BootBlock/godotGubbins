#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <godot_cpp/variant/char_string.hpp>
#include <godot_cpp/variant/string.hpp>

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

} // namespace gubbins
