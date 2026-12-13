#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// Facts about the loaded library, for a host or a test to read: `GubbinsInfo.get_version()`.
class GubbinsInfo : public godot::Object {
	GDCLASS(GubbinsInfo, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Whether the loaded library is the one its package recorded in `gubbins.gdextension`.
	enum LibraryStatus {
		LIBRARY_CURRENT, ///< The recorded SHA-256 matches this library's file.
		LIBRARY_STALE, ///< A hash is recorded for this library and its file differs: an old build is loaded.
		LIBRARY_UNRECORDED, ///< No hash is recorded: an unstaged source tree, or an exported game (its library sits
		                    ///< beside the executable, away from the addon), where the check does not apply.
	};

	/// The suite's version, from the repository's `VERSION` file at build time.
	static godot::String get_version();

	/// The feature tag of the loaded library, such as `windows.debug.x86_64`.
	static godot::String get_feature_tag();

	/// Whether the loaded library is the one its package recorded, computed on the first call and kept.
	static LibraryStatus get_library_status();
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsInfo::LibraryStatus);
