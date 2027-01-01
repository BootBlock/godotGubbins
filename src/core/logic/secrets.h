#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::logic {

/// Whether a variable, a property or a key of this name holds a secret. The name is split at capitals, digits and
/// punctuation, and its words are compared: `DBPassword`, `db_password` and `DB-PASSWORD` are one name, and neither
/// `tokenizer` nor `keyboard` is a secret.
bool is_secret_name(std::string_view name);
/// The same of a property and its parts (`login:password`): whether one of its names does.
bool has_secret_name(std::string_view property);

/// A part of a text, from `begin` up to `end`, that may hold a secret.
struct SecretPart {
	std::size_t begin = 0;
	std::size_t end = 0;
	/// The word before it that says so, from the list of such words and never from the text, or empty.
	std::string_view word;
};

/// The parts of `entry` that may hold a secret, in order and apart from one another:
///
/// - All that follows a secret name and a `:` or `=`, up to the end of the entry. Nothing looks for the end of the value,
///   because every wrong guess would show the rest of it.
/// - A private key block, the user and the password in a web address, and the key after `Bearer` or `Basic`.
///
/// `entry` is one text by itself: one message of a log, one value, one cell. Who makes the text knows its borders, and
/// nothing here looks for them. A value that this finds comes after what names it, so an entry that lost its end shows no
/// more than the whole one.
std::vector<SecretPart> find_secrets(std::string_view entry);

/// What stands in the place of a part that `word` names.
std::string hidden_mark(std::string_view word);

} // namespace gubbins::logic
