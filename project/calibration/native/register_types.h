#pragma once

#include <godot_cpp/core/class_db.hpp>

namespace calibration {

void initialise_module(godot::ModuleInitializationLevel p_level);
void uninitialise_module(godot::ModuleInitializationLevel p_level);

} // namespace calibration
