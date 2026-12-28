#pragma once

#include <filesystem>
#include <string>

namespace gubbins::remote {

/// The path that the UTF-8 `text` names. The plain constructor would read it in the system's code page on Windows.
inline std::filesystem::path path_of(const std::string &text) {
	return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

/// The UTF-8 text of `path`, with forward slashes.
inline std::string text_of(const std::filesystem::path &path) {
	const std::u8string text = path.generic_u8string();
	return std::string(text.begin(), text.end());
}

} // namespace gubbins::remote
