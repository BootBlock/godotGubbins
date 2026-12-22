#pragma once

#include <godot_cpp/variant/string_name.hpp>

namespace gubbins::capture {

/// The engine's own data behind `name`: one for each text while any name of it lives, the same on every thread, so names
/// are found and compared by it with no string compared (null for the empty name).
inline const void *key_of(const godot::StringName &name) {
	return *reinterpret_cast<const void *const *>(name._native_ptr());
}

} // namespace gubbins::capture
