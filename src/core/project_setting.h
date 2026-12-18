#pragma once

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gubbins {

/// Declares the Project Setting `name` the suite reads: shown in the editor with its type and hint, `initial` as its
/// default (a project's own value kept), and, when `restart`, marked as taking a restart to apply.
inline void declare_setting(const godot::String &name, const godot::Variant &initial, bool restart,
		godot::PropertyHint hint = godot::PROPERTY_HINT_NONE, const godot::String &hint_string = godot::String()) {
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	if (!settings->has_setting(name)) {
		settings->set_setting(name, initial);
	}
	settings->set_initial_value(name, initial);
	settings->set_restart_if_changed(name, restart);
	godot::Dictionary info;
	info["name"] = name;
	info["type"] = initial.get_type();
	info["hint"] = hint;
	info["hint_string"] = hint_string;
	settings->add_property_info(info);
}

} // namespace gubbins
