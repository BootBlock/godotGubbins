#pragma once

#include <cstdint>

namespace gubbins {

/// The module whose switch turns guidance, prompts and evidence bundles off.
inline constexpr const char *GUIDE_MODULE = "guide";

/// The shipped core guidance pack, loaded first, whatever the Project Settings say.
inline constexpr const char *CORE_GUIDANCE_PACK = "res://addons/gubbins/guidance/core";
/// The Project Setting that lists a project's own guidance packs (folders), loaded after the core pack in its order.
inline constexpr const char *GUIDANCE_PACKS_SETTING = "gubbins/guidance/packs";

/// The Project Setting of a prompt's size cap, in characters.
inline constexpr const char *PROMPT_MAX_CHARACTERS_SETTING = "gubbins/prompt/max_characters";
inline constexpr int64_t DEFAULT_PROMPT_MAX_CHARACTERS = 12'000;
/// The Project Setting that says whether a prompt is previewed before it is copied (on by default).
inline constexpr const char *PROMPT_PREVIEW_SETTING = "gubbins/prompt/preview";
/// The Project Setting of the prompt template a project uses in place of the shipped one (empty: the shipped one).
inline constexpr const char *PROMPT_TEMPLATE_SETTING = "gubbins/prompt/template";
/// The shipped prompt template.
inline constexpr const char *DEFAULT_PROMPT_TEMPLATE = "res://addons/gubbins/prompts/default.tres";

/// Declares the guide module's Project Settings; the module calls it as the library loads.
void declare_guide_settings();

} // namespace gubbins
