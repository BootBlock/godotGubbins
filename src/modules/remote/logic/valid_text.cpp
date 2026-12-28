#include "modules/remote/logic/valid_text.h"

#include <cstddef>
#include <utility>

namespace gubbins::remote {

namespace {

constexpr std::string_view REPLACEMENT = "\xEF\xBF\xBD";

/// The bytes of the whole character at `at`, or 0 where none starts there.
std::size_t character_size(std::string_view text, std::size_t at) {
	const auto byte = [text](std::size_t index) { return index < text.size() ? static_cast<unsigned char>(text[index]) : 0U; };
	const unsigned first = byte(at);
	if (first < 0x80) {
		return 1;
	}
	std::size_t size = 0;
	// The second byte has a narrower range where a shorter form, a surrogate or a number above the last would come out.
	unsigned least = 0x80;
	unsigned most = 0xBF;
	if (first >= 0xC2 && first <= 0xDF) {
		size = 2;
	} else if (first >= 0xE0 && first <= 0xEF) {
		size = 3;
		least = first == 0xE0 ? 0xA0 : least;
		most = first == 0xED ? 0x9F : most;
	} else if (first >= 0xF0 && first <= 0xF4) {
		size = 4;
		least = first == 0xF0 ? 0x90 : least;
		most = first == 0xF4 ? 0x8F : most;
	} else {
		return 0;
	}
	if (byte(at + 1) < least || byte(at + 1) > most) {
		return 0;
	}
	for (std::size_t index = 2; index < size; ++index) {
		if ((byte(at + index) & 0xC0) != 0x80) {
			return 0;
		}
	}
	return size;
}

} // namespace

std::string valid_text(std::string text) {
	std::string valid;
	// Everything before it is in `valid` already.
	std::size_t kept = 0;
	for (std::size_t at = 0; at < text.size();) {
		if (const std::size_t size = character_size(text, at); size > 0) {
			at += size;
			continue;
		}
		valid.append(text, kept, at - kept).append(REPLACEMENT);
		kept = ++at;
	}
	if (kept == 0) {
		return text;
	}
	return std::move(valid.append(text, kept));
}

} // namespace gubbins::remote
