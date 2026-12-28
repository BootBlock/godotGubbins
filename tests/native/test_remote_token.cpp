// Pins the token of the remote link. The regressions each catches: a comparison that accepts the start of the token, a
// longer text, or anything while there is no token; one that misses a difference at an end; a byte written with one
// digit, or with capitals that the other end does not expect.
#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "modules/remote/logic/token.h"

using gubbins::remote::token_matches;
using gubbins::remote::token_text;
using gubbins::remote::TokenBytes;

TEST_CASE("a token is two small hexadecimal digits a byte") {
	TokenBytes bytes{};
	bytes[0] = 0x0A;
	bytes[31] = 0xF0;
	CHECK(token_text(bytes) == "0a" + std::string(60, '0') + "f0");
}

TEST_CASE("only the whole token matches") {
	TokenBytes bytes{};
	for (std::size_t i = 0; i < bytes.size(); ++i) {
		bytes[i] = static_cast<unsigned char>(i * 7 + 1);
	}
	const std::string token = token_text(bytes);
	CHECK(token_matches(token, token));
	CHECK_FALSE(token_matches(token, ""));
	// A view, so the digit after its end is the right one: a comparison that reads on would accept it.
	CHECK_FALSE(token_matches(token, std::string_view(token).substr(0, token.size() - 1)));
	CHECK_FALSE(token_matches(token, token + "0"));
	for (std::size_t i = 0; i < token.size(); ++i) {
		CAPTURE(i);
		std::string other = token;
		other[i] = other[i] == '0' ? '1' : '0';
		CHECK_FALSE(token_matches(token, other));
	}
}

TEST_CASE("with no token, nothing matches") {
	CHECK_FALSE(token_matches("", ""));
	CHECK_FALSE(token_matches("", "0"));
}
