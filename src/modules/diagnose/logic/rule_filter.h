#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::diagnose {

/// An engine version, `major.minor` or `major.minor.patch`. A version without a patch names every patch of its minor
/// version.
struct EngineVersion {
	int major = 0;
	int minor = 0;
	/// -1 when not given.
	int patch = -1;

	/// The version `text` names, or nothing when it is not one.
	static std::optional<EngineVersion> parse(std::string_view text);
};

/// Where a rule applies: the renderers (`forward_plus`, `mobile`, `gl_compatibility`), the platforms (feature tags,
/// such as `windows`, `linux`, `android`, `web`) and the engine versions (both bounds inclusive). An empty list or
/// bound does not restrict.
struct RuleTargets {
	std::vector<std::string> renderers;
	std::vector<std::string> platforms;
	std::string min_engine;
	std::string max_engine;
};

/// Where the game runs: its renderer, its feature tags and its engine's version (with its patch).
struct Environment {
	std::string renderer;
	std::vector<std::string> features;
	EngineVersion engine;
};

/// What is wrong with `targets` (a bound that is not a version), or nothing.
std::optional<std::string> targets_problem(const RuleTargets &targets);

/// Whether a rule with `targets` applies in `environment`: its renderer listed (or none listed), one of its platforms
/// among the features (or none listed), and its engine within the bounds. A bound that is not a version never applies.
bool applies(const RuleTargets &targets, const Environment &environment);

} // namespace gubbins::diagnose
