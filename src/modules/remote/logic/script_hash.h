#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "modules/remote/logic/stable_hash.h"

namespace gubbins::remote {

/// A name for the text of a script, by which the program sees that the file is no longer what the game loaded. The mark at
/// the start of a file and the kind of its line ends do not count, because the engine may drop them as it reads.
inline std::string script_hash(std::string_view text) {
	constexpr std::string_view MARK = "\xEF\xBB\xBF";
	text.remove_prefix(text.starts_with(MARK) ? MARK.size() : 0);
	std::uint64_t hash = HASH_BASIS;
	for (const char letter : text) {
		if (letter != '\r') {
			hash = hash_with(hash, letter);
		}
	}
	return std::to_string(hash);
}

/// What a game says of one script, as a letter in its answer.
enum class ScriptState : char {
	NOT_LOADED = 'n',
	SAME = 's',
	DIFFERS = 'd',
	/// Loaded, and the game has no text of it, as in an exported game.
	NO_TEXT = 't',
};

} // namespace gubbins::remote
