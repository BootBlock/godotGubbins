#pragma once

#include <string>
#include <string_view>

namespace gubbins::remote {

/// `text` with U+FFFD in place of each byte that is part of no UTF-8 character. A launcher may write in an old code page,
/// and a strict reader of JSON refuses a whole message for one such byte.
std::string valid_text(std::string text);

} // namespace gubbins::remote
