#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace gubbins::advisor {

/// A text of the advisor before it is translated: its English source string, which is its key, and what fills each
/// `{name}` in it. The values are filled after the translation, as `GubbinsHost::translate_filled` does.
struct Sentence {
	/// What fills one placeholder.
	struct Value {
		std::string name;
		std::string text;
		/// Whether `text` is an English source string itself (a rule's title), translated before it is filled in.
		bool translated = false;
	};

	std::string key;
	std::vector<Value> values;

	bool empty() const { return key.empty(); }
	/// The sentence in English, filled: what a player reads with no translation.
	std::string english() const;
};

/// Each `{name}` of `text`, in its order: the names between a `{` and the next `}`, neither empty nor holding a `{`.
std::vector<std::string_view> placeholders_of(std::string_view text);

} // namespace gubbins::advisor
