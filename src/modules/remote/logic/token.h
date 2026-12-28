#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace gubbins::remote {

/// The random bytes of a session's token (256 bits).
using TokenBytes = std::array<unsigned char, 32>;

/// The token as a session file and a message hold it: 64 small hexadecimal digits.
std::string token_text(const TokenBytes &bytes);

/// Whether `text` has the form of a token.
bool is_token(std::string_view text);

/// Whether `given` is the token `expected`. The time does not depend on where the two differ, so a stranger cannot find
/// the token digit by digit. An empty `expected` matches nothing.
bool token_matches(std::string_view expected, std::string_view given);

} // namespace gubbins::remote
