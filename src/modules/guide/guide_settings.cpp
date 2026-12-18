#include "modules/guide/guide_settings.h"

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/project_setting.h"
#include "core/resource_packs.h"

namespace gubbins {

void declare_guide_settings() {
	declare_packs_setting(GUIDANCE_PACKS_SETTING);
	declare_setting(PROMPT_MAX_CHARACTERS_SETTING, DEFAULT_PROMPT_MAX_CHARACTERS, false, godot::PROPERTY_HINT_RANGE,
			"1000,200000,1,or_greater");
	declare_setting(PROMPT_PREVIEW_SETTING, true, false);
	declare_setting(PROMPT_TEMPLATE_SETTING, godot::String(), false, godot::PROPERTY_HINT_FILE, "*.tres,*.res");
}

} // namespace gubbins
