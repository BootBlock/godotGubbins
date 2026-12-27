#pragma once

#include <string_view>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/module_definition.h"

namespace gubbins {

/// Which of the modules compiled into the library run. A project switches a module off with the Project Setting
/// `gubbins/modules/<name>/enabled` (read as the library loads, so a change takes a restart); a module whose own switch
/// is on but which needs one that does not run stays off too. A module that does not run creates nothing, connects
/// nothing and costs nothing beyond its registered class names.
class GubbinsModules : public godot::Object {
	GDCLASS(GubbinsModules, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Whether the module `name` runs (false for one not compiled in).
	static bool is_enabled(const godot::String &name);
	/// Every module compiled in, in the order the library lists them.
	static godot::PackedStringArray get_compiled();
	/// The module `name` needs that keeps it off, or empty when it runs or its own switch is off.
	static godot::String get_blocked_by(const godot::String &name);

	/// Native code's test of a module, without a string conversion.
	static bool is_active(std::string_view name);

	/// Whether a module needs the library loaded at the core level; the library asks before any level begins.
	static bool loads_early();
	/// Starts at the core level each module that needs it; the library calls it there.
	static void start_early();

	/// Registers each module's classes and settings and decides which run; the library calls it as it loads.
	static void load();
	/// Lets each module's shared state go, in the reverse order; the library calls it as it unloads.
	static void unload();

	/// The Project Setting that switches the module `name`.
	static godot::String setting_of(std::string_view name);
};

} // namespace gubbins
