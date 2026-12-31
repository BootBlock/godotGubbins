#include "core/resource_packs.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/resource_loader.hpp>

#include "core/project_setting.h"
#include "core/text.h"

namespace gubbins {

void declare_packs_setting(const godot::String &setting) {
	declare_setting(setting, godot::PackedStringArray(), false, godot::PROPERTY_HINT_TYPE_STRING,
			godot::String::num_int64(godot::Variant::STRING) + "/" + godot::String::num_int64(godot::PROPERTY_HINT_DIR) +
					":");
}

godot::PackedStringArray configured_packs(const godot::String &shipped_pack, const godot::String &setting) {
	godot::PackedStringArray packs;
	packs.push_back(shipped_pack);
	packs.append_array(read_setting(setting, godot::PackedStringArray()));
	return packs;
}

namespace {

/// The paths of the resource files in the pack `folder`, in the order of their names.
std::vector<godot::String> pack_files(const godot::String &folder) {
	std::vector<godot::String> paths;
	godot::PackedStringArray files = godot::ResourceLoader::get_singleton()->list_directory(folder);
	files.sort();
	for (const godot::String &file : files) {
		if (file.ends_with(".tres") || file.ends_with(".res")) {
			paths.push_back(folder.path_join(file));
		}
	}
	return paths;
}

} // namespace

void PacksAhead::add(const godot::PackedStringArray &packs) {
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	for (const godot::String &pack : packs) {
		const godot::String folder = pack.trim_suffix("/");
		if (!godot::DirAccess::dir_exists_absolute(folder)) {
			continue;
		}
		for (const godot::String &path : pack_files(folder)) {
			if (!loader->has_cached(path) && loader->load_threaded_request(path) == godot::OK) {
				waiting_.push_back(path);
			}
		}
	}
}

bool PacksAhead::is_ready() {
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	std::erase_if(waiting_, [this, loader](const godot::String &path) {
		if (loader->load_threaded_get_status(path) == godot::ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
			return false;
		}
		loaded_.push_back(loader->load_threaded_get(path));
		return true;
	});
	return waiting_.empty();
}

void PacksAhead::clear() {
	for (const godot::String &path : waiting_) {
		godot::ResourceLoader::get_singleton()->load_threaded_get(path);
	}
	waiting_.clear();
	loaded_.clear();
}

PackContents collect_pack(const godot::PackedStringArray &packs, const godot::String &shipped_pack,
		const godot::StringName &class_name) {
	PackContents contents;
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	const std::string wrong_type = "the file is not a " + utf8_of(class_name);
	for (const godot::String &pack : packs) {
		const godot::String folder = pack.trim_suffix("/");
		if (!godot::DirAccess::dir_exists_absolute(folder)) {
			if (folder != shipped_pack) {
				contents.problems.push_back(PackProblem{ folder, "the pack folder does not exist" });
			}
			continue;
		}
		for (const godot::String &path : pack_files(folder)) {
			const godot::Ref<godot::Resource> resource = loader->load(path);
			if (resource.is_null() || !resource->is_class(class_name)) {
				contents.problems.push_back(PackProblem{ path, wrong_type });
				continue;
			}
			contents.resources.push_back(resource);
		}
	}
	return contents;
}

} // namespace gubbins
