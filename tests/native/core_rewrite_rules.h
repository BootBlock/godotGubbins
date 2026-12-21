#pragma once

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/advisor/logic/rewrite_target.h"
#include "modules/advisor/logic/verdict.h"

namespace gubbins::test {

/// One `[...]` section of a text resource: its heading, and its properties as written, a text's quotes and escapes
/// taken away. Enough of the format for the rewrite rules, whose every property is on a line of its own.
struct ResourceSection {
	std::string heading;
	std::map<std::string, std::string> properties;

	std::string text(const std::string &name) const {
		const auto found = properties.find(name);
		return found == properties.end() ? std::string() : found->second;
	}
	int number(const std::string &name) const {
		const std::string value = text(name);
		return value.empty() ? 0 : std::stoi(value);
	}
};

inline std::string unquoted(std::string_view value) {
	const std::size_t open = value.find('"');
	if (open == std::string_view::npos || open > 1 || value.back() != '"') {
		return std::string(value);
	}
	std::string text;
	for (std::size_t at = open + 1; at + 1 < value.size(); ++at) {
		if (value[at] == '\\') {
			++at;
		}
		text += value[at];
	}
	return text;
}

/// The texts of an array written on one line: `PackedStringArray("a", "b")`.
inline std::vector<std::string> texts_of(const std::string &written) {
	std::vector<std::string> texts;
	std::size_t open = written.find('"');
	while (open != std::string::npos) {
		const std::size_t close = written.find('"', open + 1);
		REQUIRE(close != std::string::npos);
		texts.push_back(written.substr(open + 1, close - open - 1));
		open = written.find('"', close + 1);
	}
	return texts;
}

inline std::vector<ResourceSection> read_resource(const std::filesystem::path &path) {
	std::ifstream file(path);
	REQUIRE(file.good());
	std::vector<ResourceSection> sections;
	std::string line;
	while (std::getline(file, line)) {
		const std::size_t equals = line.find(" = ");
		if (!line.empty() && line.front() == '[') {
			sections.push_back({ line, {} });
		} else if (equals != std::string::npos) {
			REQUIRE_FALSE(sections.empty());
			sections.back().properties[line.substr(0, equals)] = unquoted(std::string_view(line).substr(equals + 3));
		}
	}
	return sections;
}

/// The shipped core pack's rewrite rules, in its files' order, read without an engine: a test judges by the rules a
/// game gets, never by a copy of them. Each rule's blockers are its file's sub-resources, in their order.
inline std::vector<advisor::RewriteRuleSpec> core_rewrite_rules() {
	std::vector<std::filesystem::path> files;
	for (const std::filesystem::directory_entry &entry :
			std::filesystem::directory_iterator(std::string(GUBBINS_ADDON_DIR) + "/advisor/rules/core")) {
		if (entry.path().extension() == ".tres") {
			files.push_back(entry.path());
		}
	}
	std::sort(files.begin(), files.end());
	std::vector<advisor::RewriteRuleSpec> specs;
	for (const std::filesystem::path &path : files) {
		advisor::RewriteRuleSpec spec;
		for (const ResourceSection &section : read_resource(path)) {
			if (section.heading.starts_with("[sub_resource")) {
				spec.blockers.push_back(
						{ section.text("when"), section.text("reason"), section.text("engine_bound") == "true" });
			} else if (section.heading.starts_with("[resource")) {
				spec.id = section.text("id");
				spec.title = section.text("title");
				spec.target = static_cast<advisor::Target>(section.number("target"));
				spec.step = static_cast<advisor::Step>(section.number("step"));
				spec.targets.renderers = texts_of(section.text("renderers"));
				spec.renderer_reason = section.text("renderer_reason");
				spec.when = section.text("when");
				spec.confidence = section.text("confidence");
				spec.not_held_reason = section.text("not_held_reason");
				spec.why = section.text("why");
				spec.gain_shape = section.text("gain_shape");
				spec.guidance_id = section.text("guidance_id");
			}
		}
		specs.push_back(std::move(spec));
	}
	return specs;
}

} // namespace gubbins::test
