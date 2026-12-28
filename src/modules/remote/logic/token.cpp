#include "modules/remote/logic/token.h"

namespace gubbins::remote {

std::string token_text(const TokenBytes &bytes) {
	constexpr std::string_view DIGITS = "0123456789abcdef";
	std::string text;
	text.reserve(bytes.size() * 2);
	for (const unsigned char byte : bytes) {
		text.push_back(DIGITS[byte >> 4]);
		text.push_back(DIGITS[byte & 0xF]);
	}
	return text;
}

bool is_token(std::string_view text) {
	return text.size() == 2 * TokenBytes().size() && text.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

bool token_matches(std::string_view expected, std::string_view given) {
	if (expected.empty() || expected.size() != given.size()) {
		return false;
	}
	// `volatile` keeps the compiler from leaving the loop at the first difference.
	volatile unsigned char difference = 0;
	for (std::size_t i = 0; i < expected.size(); ++i) {
		difference = static_cast<unsigned char>(difference | (expected[i] ^ given[i]));
	}
	return difference == 0;
}

} // namespace gubbins::remote
