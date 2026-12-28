#pragma once

#include <string>
#include <string_view>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace gubbins::remote {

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

} // namespace gubbins::remote
