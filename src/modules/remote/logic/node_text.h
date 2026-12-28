#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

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

/// Whether a value with this name may be a secret, which no reply shows.
bool is_secret_name(std::string_view name);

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
	/// One line a node, two spaces further in for each level.
	std::string text() const;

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
