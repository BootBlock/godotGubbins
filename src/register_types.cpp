#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/godot.hpp>

#include "core/gubbins_info.h"
#include "core/gubbins_modules.h"

namespace gubbins {

void initialise_module(godot::ModuleInitializationLevel p_level) {
	// The core level begins only for a library that asked for it (`gubbins_library_init`).
	if (p_level == godot::MODULE_INITIALIZATION_LEVEL_CORE) {
		GubbinsModules::start_early();
		return;
	}
	if (p_level != godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GubbinsModules::load();
#if defined(DEBUG_ENABLED)
	// A stale library is a development fault (an old build left behind after an update): say so at once.
	if (GubbinsInfo::get_library_status() == GubbinsInfo::LIBRARY_STALE) {
		ERR_PRINT("godotGubbins: the loaded library (" + GubbinsInfo::get_feature_tag() +
				") differs from the one its package recorded in gubbins.gdextension. Rebuild or reinstall the addon.");
	}
#endif
}

void uninitialise_module(godot::ModuleInitializationLevel p_level) {
	if (p_level != godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GubbinsModules::unload();
}

} // namespace gubbins

extern "C" {

GDExtensionBool GDE_EXPORT gubbins_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address,
		GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	godot::GDExtensionBinding::InitObject init_object(p_get_proc_address, p_library, r_initialization);
	init_object.register_initializer(gubbins::initialise_module);
	init_object.register_terminator(gubbins::uninitialise_module);
	init_object.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
	if (init_object.init() == 0) {
		return 0;
	}
	// The engine's calls are ready now, and it reads the level after this returns. Every project keeps the scene level, so
	// the editor can reload the library, but one whose module needs the core level for this run.
	if (gubbins::GubbinsModules::loads_early()) {
		r_initialization->minimum_initialization_level = GDEXTENSION_INITIALIZATION_CORE;
	}
	return 1;
}

} // extern "C"
