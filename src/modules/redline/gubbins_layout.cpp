#include "modules/redline/gubbins_layout.h"

#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

void GubbinsLayoutTab::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_title_key", "key"), &GubbinsLayoutTab::set_title_key);
	ClassDB::bind_method(D_METHOD("get_title_key"), &GubbinsLayoutTab::get_title_key);
	ClassDB::bind_method(D_METHOD("set_items", "items"), &GubbinsLayoutTab::set_items);
	ClassDB::bind_method(D_METHOD("get_items"), &GubbinsLayoutTab::get_items);
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "title_key"), "set_title_key", "get_title_key");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "items"), "set_items", "get_items");
}

void GubbinsLayoutTab::set_title_key(const godot::StringName &key) {
	title_key_ = key;
	emit_changed();
}

void GubbinsLayoutTab::set_items(const godot::PackedStringArray &items) {
	items_ = items;
	emit_changed();
}

void GubbinsLayout::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("set_tabs", "tabs"), &GubbinsLayout::set_tabs);
	ClassDB::bind_method(D_METHOD("get_tabs"), &GubbinsLayout::get_tabs);
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::ARRAY, "tabs", godot::PROPERTY_HINT_ARRAY_TYPE,
						 "GubbinsLayoutTab"),
			"set_tabs", "get_tabs");
}

void GubbinsLayout::set_tabs(const godot::TypedArray<GubbinsLayoutTab> &tabs) {
	tabs_ = tabs;
	emit_changed();
}

} // namespace gubbins
