#include "modules/advisor/advisor_settings.h"

#include <algorithm>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/project_setting.h"
#include "core/resource_packs.h"
#include "core/text.h"

namespace gubbins {

namespace {

/// The areas whose findings a script's own work is behind.
godot::PackedStringArray default_areas() {
	return godot::PackedStringArray{ "cpu", "physics" };
}

} // namespace

void declare_advisor_settings() {
	constexpr advisor::Thresholds DEFAULTS;
	declare_setting(ADVISOR_AREAS_SETTING, default_areas(), false);
	declare_packs_setting(ADVISOR_PACKS_SETTING);
	declare_setting(ADVISOR_OVERRIDES_SETTING, godot::Dictionary(), false);
	declare_setting(STRONG_CONFIDENCE_SETTING, DEFAULTS.strong, false, godot::PROPERTY_HINT_RANGE, "0,1,0.01");
	declare_setting(MAYBE_CONFIDENCE_SETTING, DEFAULTS.maybe, false, godot::PROPERTY_HINT_RANGE, "0,1,0.01");
	declare_setting(READ_TYPES_SETTING, false, false);
	declare_setting(REWRITE_TEMPLATES_SETTING, godot::Dictionary(), false);
}

godot::PackedStringArray advised_areas() {
	return read_setting(ADVISOR_AREAS_SETTING, default_areas());
}

advisor::Thresholds configured_thresholds() {
	constexpr advisor::Thresholds DEFAULTS;
	advisor::Thresholds thresholds;
	thresholds.maybe = std::clamp(read_setting(MAYBE_CONFIDENCE_SETTING, DEFAULTS.maybe), 0.0, 1.0);
	thresholds.strong = std::max(read_setting(STRONG_CONFIDENCE_SETTING, DEFAULTS.strong), thresholds.maybe);
	return thresholds;
}

godot::String rewrite_template_path(advisor::Target target) {
	const godot::String name = string_of(advisor::target_name(target));
	const godot::Dictionary own = read_setting(REWRITE_TEMPLATES_SETTING, godot::Dictionary());
	const godot::String named = godot::String(own.get(name, godot::String())).strip_edges();
	return named.is_empty() ? godot::String(REWRITE_TEMPLATES).path_join(name + godot::String(".tres")) : named;
}

} // namespace gubbins
