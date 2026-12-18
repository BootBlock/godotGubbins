#include "modules/diagnose/logic/rule_filter.h"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <system_error>

namespace gubbins::diagnose {

namespace {

/// Reads one whole number of a version, from `text` at `at`, moving `at` past it.
bool read_part(std::string_view text, std::size_t &at, int &part) {
	const char *first = text.data() + at;
	const char *last = text.data() + text.size();
	const auto parsed = std::from_chars(first, last, part);
	if (parsed.ec != std::errc() || parsed.ptr == first || part < 0) {
		return false;
	}
	at = static_cast<std::size_t>(parsed.ptr - text.data());
	return true;
}

/// How `version` compares with `bound` over the parts `bound` gives: below 0, 0 or above 0.
int compare_to(const EngineVersion &version, const EngineVersion &bound) {
	if (version.major != bound.major) {
		return version.major < bound.major ? -1 : 1;
	}
	if (version.minor != bound.minor) {
		return version.minor < bound.minor ? -1 : 1;
	}
	if (bound.patch < 0 || version.patch == bound.patch) {
		return 0;
	}
	return std::max(version.patch, 0) < bound.patch ? -1 : 1;
}

bool listed(const std::vector<std::string> &list, std::string_view value) {
	return std::find(list.begin(), list.end(), value) != list.end();
}

} // namespace

std::optional<EngineVersion> EngineVersion::parse(std::string_view text) {
	EngineVersion version;
	std::size_t at = 0;
	if (!read_part(text, at, version.major) || at >= text.size() || text[at] != '.') {
		return std::nullopt;
	}
	++at;
	if (!read_part(text, at, version.minor)) {
		return std::nullopt;
	}
	if (at < text.size()) {
		if (text[at] != '.') {
			return std::nullopt;
		}
		++at;
		if (!read_part(text, at, version.patch) || at != text.size()) {
			return std::nullopt;
		}
	}
	return version;
}

std::optional<std::string> targets_problem(const RuleTargets &targets) {
	for (const std::string *bound : { &targets.min_engine, &targets.max_engine }) {
		if (!bound->empty() && !EngineVersion::parse(*bound).has_value()) {
			return "'" + *bound + "' is not an engine version (such as 4.8 or 4.8.1)";
		}
	}
	return std::nullopt;
}

bool applies(const RuleTargets &targets, const Environment &environment) {
	if (!targets.renderers.empty() && !listed(targets.renderers, environment.renderer)) {
		return false;
	}
	if (!targets.platforms.empty() &&
			std::none_of(targets.platforms.begin(), targets.platforms.end(),
					[&environment](const std::string &platform) { return listed(environment.features, platform); })) {
		return false;
	}
	if (!targets.min_engine.empty()) {
		const std::optional<EngineVersion> bound = EngineVersion::parse(targets.min_engine);
		if (!bound.has_value() || compare_to(environment.engine, *bound) < 0) {
			return false;
		}
	}
	if (!targets.max_engine.empty()) {
		const std::optional<EngineVersion> bound = EngineVersion::parse(targets.max_engine);
		if (!bound.has_value() || compare_to(environment.engine, *bound) > 0) {
			return false;
		}
	}
	return true;
}

} // namespace gubbins::diagnose
