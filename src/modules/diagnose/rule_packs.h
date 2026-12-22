#pragma once

#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/diagnose/gubbins_rule.h"
#include "modules/diagnose/logic/rule_engine.h"

namespace gubbins {

/// The shipped core pack, loaded first, whatever the Project Settings say.
inline constexpr const char *CORE_PACK = "res://addons/gubbins/rules/core";
/// The Project Setting that lists a project's own packs (folders), loaded after the core pack in its order.
inline constexpr const char *PACKS_SETTING = "gubbins/rules/packs";
/// The Project Setting of a project's overrides: a rule id to `off`, `on`, `info`, `warning` or `critical`.
inline constexpr const char *OVERRIDES_SETTING = "gubbins/rules/overrides";

/// Declares the two settings in the Project Settings; the diagnose module calls it as the library loads.
void declare_rule_settings();

/// The rules a diagnosis loads, with what went wrong finding them.
struct CollectedRules {
	std::vector<godot::Ref<GubbinsRule>> rules;
	std::vector<diagnose::LoadProblem> problems;
};

/// Every rule of `packs`, in order: each pack a folder of rule resources (`.tres` or `.res`), read in the order of
/// their file names. A file that is not a `GubbinsRule` is reported; a pack folder that does not exist is reported,
/// except the core pack's (a build may ship without it).
CollectedRules collect_rules(const godot::PackedStringArray &packs);

/// The packs a project loads: the core pack, then those of `PACKS_SETTING`.
godot::PackedStringArray configured_packs();

/// The project's overrides of one kind of rule, from the Project Setting `setting` (a rule id to a text that
/// `RuleOverride::parse` reads); a value that is not one is reported to `problems`.
diagnose::RuleOverrides configured_overrides(
		const godot::String &setting, std::vector<diagnose::LoadProblem> &problems);

/// Where the game runs: its renderer, the engine's version, and each platform `rules` name that is one of its feature
/// tags (`OS.has_feature`, which answers custom export tags too).
diagnose::Environment current_environment(const std::vector<godot::Ref<GubbinsRule>> &rules);

} // namespace gubbins
