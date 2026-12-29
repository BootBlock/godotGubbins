#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/logic/redactor.h"

namespace gubbins::remote {

/// What a search of the scene tree looks for.
struct NodeSearch {
	enum class By : std::uint8_t {
		NAME, ///< A pattern with `*` and `?`.
		CLASS, ///< A class of the engine or of a script, or one that extends it.
		GROUP,
	};
	By by = By::NAME;
	std::string what;
};

/// Reads a name pattern, `class:Name` or `group:name`. Nothing where a name is missing.
std::optional<NodeSearch> read_search(std::string_view text);

/// Whether all of `name` fits `pattern`, where `*` is any text and `?` is one character. The case of ASCII letters does
/// not matter.
bool fits_pattern(std::string_view name, std::string_view pattern);

/// The most characters of a string that an agent sees.
inline constexpr std::size_t SHOWN_CHARACTERS = 400;
/// The most characters of a string that go into a `marked_string`. A private value that begins in the shown part has at
/// least 400 characters here, so the redactor knows it.
inline constexpr std::size_t READ_CHARACTERS = 2 * SHOWN_CHARACTERS;

/// A string of the game inside a longer text, as it is. The redactor must see it before it is cut and before its line
/// breaks become letters, so `finish_strings` does both later. `is_cut` says that the string goes on after `text`.
std::string marked_string(std::string_view text, bool is_cut = false);
/// Calls `clean` for each marked string of `text` and for each part between them, then cuts the string, escapes it and puts it in quotes. For a string that is cut
/// already, `clean` gets the length of the end that it must leave out (`Redactor::redact`): the cut may be in a private value.
std::string finish_strings(std::string_view text, const std::function<void(std::string &, std::size_t)> &clean);

/// The name that an editor hint of an enum (`Stop,Pass,Ignore`, or `Low:1,High:5`) gives `value`, or nothing.
std::optional<std::string_view> enum_name(std::string_view hint, std::int64_t value);

/// The nodes that a walk found, as plain values. Many nodes share few classes and scripts, so each of those is kept once.
class NodeLines {
public:
	NodeLines() = default;
	NodeLines(const NodeLines &) = delete;
	NodeLines &operator=(const NodeLines &) = delete;

	/// The number of the class and script with `text`.
	std::size_t kind(const std::string &text);
	/// Adds a node. `name` is its name, or its path in a search, where `depth` is 0.
	void add(std::string name, std::size_t kind, std::int32_t depth, std::int32_t children);
	std::size_t size() const { return lines_.size(); }
	/// One line and one entry a node, two spaces further in for each level.
	logic::TextEntries entries() const;

private:
	struct Line {
		std::string name;
		std::size_t kind = 0;
		std::int32_t depth = 0;
		std::int32_t children = 0;
	};
	/// Each kind with its number, and the kinds by their numbers. A map never moves its keys.
	std::unordered_map<std::string, std::size_t> numbers_;
	std::vector<const std::string *> kinds_;
	std::vector<Line> lines_;
};

} // namespace gubbins::remote
