#pragma once

#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/advisor/logic/rewrite_target.h"
#include "modules/advisor/logic/verdict.h"

namespace gubbins {

/// The module whose switch turns the rewrite advice off.
inline constexpr const char *ADVISOR_MODULE = "advisor";

/// The shipped rewrite rules, loaded first, whatever the Project Settings say.
inline constexpr const char *CORE_REWRITE_PACK = "res://addons/gubbins/advisor/rules/core";
/// The shipped calibration, which holds no entry until its pairs are timed.
inline constexpr const char *SHIPPED_CALIBRATION = "res://addons/gubbins/advisor/calibration.tres";
/// The folder of the shipped rewrite prompt templates, one a target: `<target>.tres`.
inline constexpr const char *REWRITE_TEMPLATES = "res://addons/gubbins/prompts/rewrite";

/// The Project Setting of the areas of the findings it advises on (`GubbinsRule.area`).
inline constexpr const char *ADVISOR_AREAS_SETTING = "gubbins/advisor/areas";
/// The Project Setting that lists a project's own packs of rewrite rules (folders), loaded after the core pack.
inline constexpr const char *ADVISOR_PACKS_SETTING = "gubbins/advisor/packs";
/// The Project Setting of a project's overrides: a rewrite rule's id to `off` or `on`.
inline constexpr const char *ADVISOR_OVERRIDES_SETTING = "gubbins/advisor/overrides";
/// The Project Settings of the confidence from which advice is strong, and from which it is given at all.
inline constexpr const char *STRONG_CONFIDENCE_SETTING = "gubbins/advisor/strong_confidence";
inline constexpr const char *MAYBE_CONFIDENCE_SETTING = "gubbins/advisor/maybe_confidence";
/// The Project Setting that lets the advisor ask the engine for the types in a script (`TypeReader`). Off by default: the
/// process that it starts compiles the scripts of preloaded scenes and can compile those of autoloads, and then runs
/// their `_static_init`.
inline constexpr const char *READ_TYPES_SETTING = "gubbins/advisor/read_types";
/// The Project Setting of a project's own rewrite prompt templates: a target's name (`native_cpp`) to a file.
inline constexpr const char *REWRITE_TEMPLATES_SETTING = "gubbins/advisor/templates";

/// Declares the advisor module's Project Settings; the module calls it as the library loads.
void declare_advisor_settings();

/// The areas and the thresholds the project sets.
godot::PackedStringArray advised_areas();
advisor::Thresholds configured_thresholds();
/// The path of the project's prompt template for `target`: its own, else the shipped one.
godot::String rewrite_template_path(advisor::Target target);

} // namespace gubbins
