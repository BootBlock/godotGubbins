#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace gubbins {

/// The UTF-16 text that Windows takes, from the UTF-8 `text`.
inline std::wstring wide_of(std::string_view text) {
	if (text.empty()) {
		return {};
	}
	const int size = static_cast<int>(text.size());
	std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0)), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(), static_cast<int>(wide.size()));
	return wide;
}

/// The UTF-8 text of the UTF-16 `wide`.
inline std::string narrow_of(std::wstring_view wide) {
	if (wide.empty()) {
		return {};
	}
	const int size = static_cast<int>(wide.size());
	std::string text(
			static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, wide.data(), size, nullptr, 0, nullptr, nullptr)), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), size, text.data(), static_cast<int>(text.size()), nullptr, nullptr);
	return text;
}

/// `argument` as the program that starts takes it apart again (`CommandLineToArgvW`).
inline std::wstring argument_text(const std::wstring &argument) {
	if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
		return argument;
	}
	std::wstring text = L"\"";
	std::size_t slashes = 0;
	for (const wchar_t character : argument) {
		if (character == L'\\') {
			++slashes;
			continue;
		}
		// Slashes count double only before a quote.
		text.append(character == L'"' ? slashes * 2 + 1 : slashes, L'\\');
		slashes = 0;
		text.push_back(character);
	}
	text.append(slashes * 2, L'\\');
	return text + L"\"";
}

} // namespace gubbins
