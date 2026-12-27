#include "modules/advisor/logic/sentence.h"

#include <cstddef>

namespace gubbins::advisor {

std::string Sentence::english() const {
	std::string filled = key;
	for (const Value &value : values) {
		const std::string placeholder = "{" + value.name + "}";
		std::size_t at = filled.find(placeholder);
		while (at != std::string::npos) {
			filled.replace(at, placeholder.size(), value.text);
			at = filled.find(placeholder, at + value.text.size());
		}
	}
	return filled;
}

std::vector<std::string_view> placeholders_of(std::string_view text) {
	std::vector<std::string_view> names;
	std::size_t open = text.find('{');
	while (open != std::string_view::npos) {
		const std::size_t end = text.find_first_of("{}", open + 1);
		if (end == std::string_view::npos) {
			break;
		}
		if (text[end] == '{') {
			open = end;
			continue;
		}
		if (end > open + 1) {
			names.push_back(text.substr(open + 1, end - open - 1));
		}
		open = text.find('{', end);
	}
	return names;
}

} // namespace gubbins::advisor
