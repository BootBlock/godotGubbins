#pragma once

#include <cstdint>

#include <godot_cpp/classes/resource_format_loader.hpp>

namespace gubbins {

/// Gives the engine's global random numbers a fixed seed before any node of the game is made. The engine takes one from the
/// clock as it makes the scene tree, and makes the autoloads and the first scene before it calls an extension again. The
/// first file that it loads after the tree is there comes between the two, so this looks at that file and loads none.
class GubbinsRandomSeed : public godot::ResourceFormatLoader {
	GDCLASS(GubbinsRandomSeed, godot::ResourceFormatLoader)

public:
	/// Only while the library loads.
	static void set(std::int64_t seed);
	/// Sets the seed now, for a game that loaded no file. Without `set`, or after the first file, it does nothing.
	static void set_late();
	/// Whether the engine has the seed.
	static bool is_set();
	/// As the library ends.
	static void close();

	bool _recognize_path(const godot::String &path, const godot::StringName &type) const override;

protected:
	static void _bind_methods() {}
};

} // namespace gubbins
