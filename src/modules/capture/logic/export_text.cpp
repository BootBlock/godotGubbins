#include "modules/capture/logic/export_text.h"

#include <array>
#include <charconv>
#include <cmath>

namespace gubbins::capture {

namespace {

/// Room for any double written fixed with up to 9 places below 1e300, and any shortest form.
constexpr std::size_t NUMBER_ROOM = 352;

} // namespace

void append_json_string(std::string &out, std::string_view text) {
	constexpr std::string_view HEX = "0123456789abcdef";
	out += '"';
	for (const char c : text) {
		const auto byte = static_cast<unsigned char>(c);
		if (c == '"' || c == '\\') {
			out += '\\';
			out += c;
		} else if (c == '\n') {
			out += "\\n";
		} else if (c == '\r') {
			out += "\\r";
		} else if (c == '\t') {
			out += "\\t";
		} else if (byte < 0x20) {
			out += "\\u00";
			out += HEX[byte >> 4];
			out += HEX[byte & 0x0f];
		} else {
			out += c;
		}
	}
	out += '"';
}

void append_csv_field(std::string &out, std::string_view text) {
	if (text.find_first_of(",\"\r\n") == std::string_view::npos) {
		out += text;
		return;
	}
	out += '"';
	for (const char c : text) {
		if (c == '"') {
			out += '"';
		}
		out += c;
	}
	out += '"';
}

void append_fixed(std::string &out, double value, int decimals) {
	std::array<char, NUMBER_ROOM> number{};
	const std::to_chars_result written =
			std::to_chars(number.data(), number.data() + number.size(), value, std::chars_format::fixed, decimals);
	out.append(number.data(), written.ptr);
}

void append_shortest(std::string &out, double value) {
	std::array<char, NUMBER_ROOM> number{};
	// NAN fails every comparison, so it never reaches the cast.
	const bool whole = value < 1e15 && value > -1e15 && value == std::trunc(value);
	const std::to_chars_result written = whole ?
			std::to_chars(number.data(), number.data() + number.size(), static_cast<std::int64_t>(value)) :
			std::to_chars(number.data(), number.data() + number.size(), value);
	out.append(number.data(), written.ptr);
}

void append_integer(std::string &out, std::int64_t value) {
	std::array<char, 24> number{};
	const std::to_chars_result written = std::to_chars(number.data(), number.data() + number.size(), value);
	out.append(number.data(), written.ptr);
}

} // namespace gubbins::capture
