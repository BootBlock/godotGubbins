#include "modules/redline/gubbins_pins.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_saver.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

godot::Ref<GubbinsPins> GubbinsPins::shared_;

void GubbinsPins::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("set_ids", "ids"), &GubbinsPins::set_ids);
	ClassDB::bind_method(D_METHOD("get_ids"), &GubbinsPins::get_ids);
	ClassDB::bind_method(D_METHOD("has", "id"), &GubbinsPins::has);
	ClassDB::bind_method(D_METHOD("toggle", "id"), &GubbinsPins::toggle);
	ClassDB::bind_static_method("GubbinsPins", D_METHOD("get_shared"), &GubbinsPins::get_shared);
	ClassDB::bind_static_method("GubbinsPins", D_METHOD("save_shared"), &GubbinsPins::save_shared);
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::PACKED_STRING_ARRAY, "ids"), "set_ids", "get_ids");
}

void GubbinsPins::set_ids(const godot::PackedStringArray &ids) {
	ids_ = ids;
	emit_changed();
}

bool GubbinsPins::toggle(const godot::String &id) {
	const int64_t at = ids_.find(id);
	if (at >= 0) {
		ids_.remove_at(at);
	} else {
		ids_.push_back(id);
	}
	emit_changed();
	return at < 0;
}

godot::Ref<GubbinsPins> GubbinsPins::get_shared() {
	if (shared_.is_valid()) {
		return shared_;
	}
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	godot::Ref<GubbinsPins> loaded;
	if (loader->exists(SAVE_PATH, "GubbinsPins")) {
		loaded = loader->load(SAVE_PATH, "GubbinsPins", godot::ResourceLoader::CACHE_MODE_IGNORE);
	}
	if (loaded.is_null() && loader->exists(DEFAULT_PATH, "GubbinsPins")) {
		// A copy, so the player's pins never edit the shipped preset.
		const godot::Ref<GubbinsPins> preset = loader->load(DEFAULT_PATH, "GubbinsPins");
		if (preset.is_valid()) {
			loaded.instantiate();
			loaded->set_ids(preset->get_ids());
		}
	}
	if (loaded.is_null()) {
		loaded.instantiate();
	}
	shared_ = loaded;
	return shared_;
}

godot::Error GubbinsPins::save_shared() {
	const godot::Ref<GubbinsPins> pins = get_shared();
	const godot::String folder = godot::String(SAVE_PATH).get_base_dir();
	const godot::Error made = godot::DirAccess::make_dir_recursive_absolute(folder);
	if (made != godot::OK) {
		return made;
	}
	return godot::ResourceSaver::get_singleton()->save(pins, SAVE_PATH);
}

void GubbinsPins::free_shared() {
	shared_.unref();
}

} // namespace gubbins
