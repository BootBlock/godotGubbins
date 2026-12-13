#pragma once

#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

void initialise_module(godot::ModuleInitializationLevel p_level);
void uninitialise_module(godot::ModuleInitializationLevel p_level);

} // namespace gubbins
