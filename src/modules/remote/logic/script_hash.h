#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace gubbins::remote {

/// A name for the text of a script, by which the program sees that the file is no longer what the game loaded. The mark at
/// the start of a file and the kind of its line ends do not count, because the engine may drop them as it reads.
inline std::string script_hash(std::string_view text) {
	constexpr std::string_view MARK = "\xEF\xBB\xBF";
	constexpr std::uint64_t BASIS = 14'695'981'039'346'656'037U;
	constexpr std::uint64_t PRIME = 1'099'511'628'211U;
	text.remove_prefix(text.starts_with(MARK) ? MARK.size() : 0);
	std::uint64_t hash = BASIS;
	for (const char letter : text) {
		if (letter != '\r') {
			hash = (hash ^ static_cast<unsigned char>(letter)) * PRIME;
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
