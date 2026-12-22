#include "modules/gpu_passes/logic/pass_grammar.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace gubbins::gpu_passes {

namespace {

/// What the engine starts the names of a viewport's own measure with.
constexpr std::string_view VIEWPORT_MARK = "vp_";
constexpr char GROUP_OPENS = '>';
constexpr char GROUP_CLOSES = '<';

/// `name` past a group's sign and the spaces after it.
std::string_view group_name(std::string_view name) {
	name.remove_prefix(1);
	name.remove_prefix(std::min(name.find_first_not_of(' '), name.size()));
	return name;
}

/// The levels of `label`, an empty one left out; the whole label where that leaves none.
std::vector<std::string_view> levels_of(std::string_view label, std::string_view separators) {
	std::vector<std::string_view> levels;
	for (std::size_t from = 0; from < label.size();) {
		const std::size_t to = std::min(label.find_first_of(separators, from), label.size());
		if (to > from) {
			levels.push_back(label.substr(from, to - from));
		}
		from = to + 1;
	}
	if (levels.empty()) {
		levels.push_back(label);
	}
	return levels;
}

} // namespace

MarkName PassGrammar::read(std::string_view name) const {
	if (name.starts_with(VIEWPORT_MARK)) {
		return { MarkKind::EDGE, {} };
	}
	for (const auto &[suffix, kind] : { std::pair(std::string_view(begin), MarkKind::BEGIN),
				 std::pair(std::string_view(end), MarkKind::END) }) {
		if (suffix.empty() || name.size() <= suffix.size() || !name.ends_with(suffix)) {
			continue;
		}
		std::string_view label = name.substr(0, name.size() - suffix.size());
		if (!prefix.empty() && label.size() > prefix.size() && label.starts_with(prefix)) {
			label.remove_prefix(prefix.size());
		}
		return { kind, levels_of(label, separators) };
	}
	if (name.starts_with(GROUP_OPENS)) {
		return { MarkKind::GROUP_OPEN, { group_name(name) } };
	}
	if (name.starts_with(GROUP_CLOSES)) {
		return { MarkKind::GROUP_CLOSE, { group_name(name) } };
	}
	return { MarkKind::POINT, { name } };
}

} // namespace gubbins::gpu_passes
