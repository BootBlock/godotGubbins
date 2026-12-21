#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "arithmetic_loop/arithmetic_loop.h"
#include "container_churn/container_churn.h"
#include "engine_call_loop/engine_call_loop.h"
#include "per_element_motion/per_element_motion.h"
#include "string_building/string_building.h"

namespace calibration {

void initialise_module(godot::ModuleInitializationLevel p_level) {
	if (p_level != godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(CalibrationArithmeticLoop);
	GDREGISTER_CLASS(CalibrationContainerChurn);
	GDREGISTER_CLASS(CalibrationEngineCallLoop);
	GDREGISTER_CLASS(CalibrationPerElementMotion);
	GDREGISTER_CLASS(CalibrationStringBuilding);
}

/// Nothing to undo: godot-cpp unregisters the classes, and the library holds no state of its own.
void uninitialise_module(godot::ModuleInitializationLevel) {}

} // namespace calibration

extern "C" {

GDExtensionBool GDE_EXPORT calibration_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address,
		GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	godot::GDExtensionBinding::InitObject init_object(p_get_proc_address, p_library, r_initialization);
	init_object.register_initializer(calibration::initialise_module);
	init_object.register_terminator(calibration::uninitialise_module);
	init_object.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_object.init();
}

} // extern "C"
