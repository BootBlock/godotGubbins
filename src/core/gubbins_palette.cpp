#include "core/gubbins_palette.h"

#include <godot_cpp/core/class_db.hpp>

#include "core/default_palette.h"
#include "core/text.h"

namespace gubbins {

void GubbinsPalette::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("set_colours", "colours"), &GubbinsPalette::set_colours);
	ClassDB::bind_method(D_METHOD("get_colours"), &GubbinsPalette::get_colours);
	ClassDB::bind_method(D_METHOD("get_colour", "role"), &GubbinsPalette::get_colour);
	ClassDB::bind_method(D_METHOD("has_colour", "role"), &GubbinsPalette::has_colour);
	ClassDB::bind_static_method("GubbinsPalette", D_METHOD("get_default_roles"), &GubbinsPalette::get_default_roles);
	ClassDB::bind_static_method("GubbinsPalette", D_METHOD("default_colour", "role"), &GubbinsPalette::default_colour);

	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::DICTIONARY, "colours", godot::PROPERTY_HINT_DICTIONARY_TYPE,
						 "StringName;Color"),
			"set_colours", "get_colours");
}

void GubbinsPalette::set_colours(const godot::Dictionary &colours) {
	colours_ = colours;
	emit_changed();
}

godot::Color GubbinsPalette::get_colour(const godot::StringName &role) const {
	const godot::Variant held = colours_.get(role, godot::Variant());
	if (held.get_type() == godot::Variant::COLOR) {
		return held;
	}
	return default_colour(role);
}

godot::PackedStringArray GubbinsPalette::get_default_roles() {
	godot::PackedStringArray roles;
	for (const PaletteEntry &entry : DEFAULT_PALETTE) {
		roles.push_back(string_of(entry.role));
	}
	return roles;
}

godot::Color GubbinsPalette::default_colour(const godot::StringName &role) {
	const PaletteEntry &entry = default_colour_of(utf8_of(role));
	return godot::Color(entry.r, entry.g, entry.b, entry.a);
}

} // namespace gubbins
