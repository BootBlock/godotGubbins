#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace gubbins::logic {

/// Whether a variable, a property or a key of this name holds a secret. The name is split at capitals, digits and
/// punctuation, and its words are compared: `DBPassword`, `db_password` and `DB-PASSWORD` are one name, and neither
/// `tokenizer` nor `keyboard` is a secret.
bool is_secret_name(std::string_view name);

/// A part of a text, from `begin` up to `end`.
struct TextRange {
	std::size_t begin = 0;
	std::size_t end = 0;
};

/// The parts of `text` that may hold a secret, in order and apart from one another. In doubt it is a secret:
///
/// - After a secret name and a `:` or `=`, the rest of the line. Nothing looks for the end of the value there, because a
///   wrong guess would show the rest of it. If a quote or a bracket is open where the line ends, or may be, the rest of
///   the text goes too. If the rest of the line is blank, the next line with a text goes.
/// - A private key block, up to its end or that of the text.
/// - The user and the password in a web address, and the key after `Bearer` or `Basic`.
///
/// `text` is one message or one value. Two of them in one text could hide each other. A value that this finds always comes
/// after what names it, so a text that lost its end shows no more than the whole one.
std::vector<TextRange> find_secrets(std::string_view text);

} // namespace gubbins::logic
