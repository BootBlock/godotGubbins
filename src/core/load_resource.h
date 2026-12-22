#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// Loads the `T` at `path` when one exists there, so a missing or optional file (a shipped default, a player's save)
/// gives a null reference without an engine error. `cache_mode` is the loader's: `CACHE_MODE_IGNORE` reads the file
/// afresh rather than sharing the cached resource.
template <typename T>
godot::Ref<T> load_if_exists(const godot::String &path,
		godot::ResourceLoader::CacheMode cache_mode = godot::ResourceLoader::CACHE_MODE_REUSE) {
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	const godot::String type = T::get_class_static();
	if (!loader->exists(path, type)) {
		return godot::Ref<T>();
	}
	return loader->load(path, type, cache_mode);
}

/// The `T` at `path` where the game holds it already, else a null reference: nothing is read from the disk, compiled or
/// run for it.
template <typename T>
godot::Ref<T> cached_or_null(const godot::String &path) {
	return godot::ResourceLoader::get_singleton()->has_cached(path) ? load_if_exists<T>(path) : godot::Ref<T>();
}

} // namespace gubbins
