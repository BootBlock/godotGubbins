#include "modules/xr/xr_settings.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/project_settings.hpp>

#include "core/gubbins_modules.h"
#include "core/project_setting.h"

namespace gubbins::xr {

namespace {

/// The setting `name` with the override of this platform or feature in force, as the engine reads its own.
bool read_switch(const godot::String &name, bool fallback) {
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	return settings->has_setting(name) ? static_cast<bool>(settings->get_setting_with_override(name)) : fallback;
}

} // namespace

LoadSwitches read_load_switches() {
	LoadSwitches switches;
	switches.measure = read_switch(MEASURE_SETTING, false);
	switches.module = read_setting(GubbinsModules::setting_of(XR_MODULE), true);
	switches.openxr = read_switch("xr/openxr/enabled", false);
	switches.editor = godot::Engine::get_singleton()->is_editor_hint();
	return switches;
}

void declare_xr_settings() {
	declare_setting(MEASURE_SETTING, false, true);
}

} // namespace gubbins::xr
