#include "core/gubbins_info.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gubbins {

namespace {

// Staging and packaging write the SHA-256 of every library into this section of gubbins.gdextension.
constexpr const char *BUILD_SECTION = "gubbins_build";

#if defined(_WIN32)
constexpr const char *PLATFORM = "windows";
#elif defined(__linux__)
constexpr const char *PLATFORM = "linux";
#else
#error "godotGubbins builds for Windows and Linux only."
#endif

#if defined(DEBUG_ENABLED)
constexpr const char *BUILD = "debug";
#else
constexpr const char *BUILD = "release";
#endif

#if defined(_M_X64) || defined(__x86_64__)
constexpr const char *ARCH = "x86_64";
#else
#error "godotGubbins builds for x86_64 only."
#endif

godot::String loaded_library_path() {
	godot::String path;
	godot::gdextension_interface::get_library_path(godot::gdextension_interface::library,
			reinterpret_cast<GDExtensionUninitializedStringPtr>(path._native_ptr()));
	return path;
}

GubbinsInfo::LibraryStatus compute_library_status() {
	const godot::String library = loaded_library_path();
	// The library sits in the addon's bin/ folder, beside which the .gdextension lives.
	const godot::String descriptor = library.get_base_dir().get_base_dir().path_join("gubbins.gdextension");
	godot::Ref<godot::ConfigFile> config;
	config.instantiate();
	if (config->load(descriptor) != godot::OK) {
		return GubbinsInfo::LIBRARY_UNRECORDED;
	}
	const godot::String recorded = config->get_value(BUILD_SECTION, GubbinsInfo::get_feature_tag(), godot::String());
	if (recorded.is_empty()) {
		return GubbinsInfo::LIBRARY_UNRECORDED;
	}
	return godot::FileAccess::get_sha256(library) == recorded ? GubbinsInfo::LIBRARY_CURRENT
															 : GubbinsInfo::LIBRARY_STALE;
}

} // namespace

void GubbinsInfo::_bind_methods() {
	godot::ClassDB::bind_static_method("GubbinsInfo", godot::D_METHOD("get_version"), &GubbinsInfo::get_version);
	godot::ClassDB::bind_static_method("GubbinsInfo", godot::D_METHOD("get_feature_tag"),
			&GubbinsInfo::get_feature_tag);
	godot::ClassDB::bind_static_method("GubbinsInfo", godot::D_METHOD("get_library_status"),
			&GubbinsInfo::get_library_status);
	BIND_ENUM_CONSTANT(LIBRARY_CURRENT);
	BIND_ENUM_CONSTANT(LIBRARY_STALE);
	BIND_ENUM_CONSTANT(LIBRARY_UNRECORDED);
}

godot::String GubbinsInfo::get_version() {
	return godot::String(GUBBINS_VERSION);
}

godot::String GubbinsInfo::get_feature_tag() {
	return godot::String(PLATFORM) + "." + BUILD + "." + ARCH;
}

GubbinsInfo::LibraryStatus GubbinsInfo::get_library_status() {
	static const LibraryStatus status = compute_library_status();
	return status;
}

} // namespace gubbins
