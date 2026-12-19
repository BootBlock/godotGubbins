#include "core/gubbins_ui_theme.h"

#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "core/gubbins_host.h"

namespace gubbins {

namespace {

const char *const KEY_ROLE = "role";
const char *const KEY_MIX = "mix";
const char *const KEY_AMOUNT = "amount";
const char *const KEY_ALPHA = "alpha";

/// One colour of a theme a binding names.
struct Binding {
	godot::StringName type;
	godot::StringName name;
	/// The style box's colour property, or empty for a colour item.
	godot::StringName property;
};

/// One binding's recipe.
struct Recipe {
	godot::StringName role;
	godot::StringName mix;
	double amount = 0.0;
	double alpha = -1.0;
};

/// Reads `key` as a colour of `theme`: false, with `fault` said, when it names none.
bool read_binding(const godot::Theme &theme, const godot::String &key, Binding &binding, godot::String &fault) {
	const godot::PackedStringArray parts = key.split("/");
	if (parts.size() != 3 || parts[0].is_empty() || parts[2].is_empty()) {
		fault = "is not Type/colors/name or Type/styles/name:property";
		return false;
	}
	binding.type = parts[0];
	if (parts[1] == "colors") {
		binding.name = parts[2];
		if (!theme.has_color(binding.name, binding.type)) {
			fault = "names no colour of the theme";
			return false;
		}
		return true;
	}
	if (parts[1] != "styles") {
		fault = "binds neither a colour (colors) nor a style box (styles)";
		return false;
	}
	const godot::PackedStringArray style = parts[2].split(":");
	if (style.size() != 2 || style[0].is_empty() || style[1].is_empty()) {
		fault = "names a style box without the colour property to paint (Type/styles/name:property)";
		return false;
	}
	binding.name = style[0];
	binding.property = style[1];
	if (!theme.has_stylebox(binding.name, binding.type)) {
		fault = "names no style box of the theme";
		return false;
	}
	const godot::Ref<godot::StyleBox> box = theme.get_stylebox(binding.name, binding.type);
	if (box.is_null() || box->get(binding.property).get_type() != godot::Variant::COLOR) {
		fault = "names a property the style box has no colour of";
		return false;
	}
	return true;
}

bool read_share(const godot::Dictionary &recipe, const char *key, double &share, godot::String &fault) {
	const godot::Variant value = recipe.get(key, godot::Variant());
	if (value.get_type() != godot::Variant::FLOAT && value.get_type() != godot::Variant::INT) {
		fault = godot::String("has a ") + key + " that is not a number";
		return false;
	}
	share = value;
	if (share < 0.0 || share > 1.0) {
		fault = godot::String("has a ") + key + " outside 0 to 1";
		return false;
	}
	return true;
}

/// Reads `value` as a recipe: false, with `fault` said, when it is not one.
bool read_recipe(const godot::Variant &value, Recipe &recipe, godot::String &fault) {
	if (value.get_type() != godot::Variant::DICTIONARY) {
		fault = "has a recipe that is not a Dictionary";
		return false;
	}
	const godot::Dictionary dictionary = value;
	const godot::Array keys = dictionary.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		const godot::String key = keys[index];
		if (key != KEY_ROLE && key != KEY_MIX && key != KEY_AMOUNT && key != KEY_ALPHA) {
			fault = "has a recipe key it does not know: " + key;
			return false;
		}
	}
	recipe.role = godot::StringName(dictionary.get(KEY_ROLE, godot::String()));
	if (recipe.role.is_empty()) {
		fault = "has a recipe with no role";
		return false;
	}
	if (dictionary.has(KEY_MIX) != dictionary.has(KEY_AMOUNT)) {
		fault = "has a mix without an amount, or an amount without a mix";
		return false;
	}
	if (dictionary.has(KEY_MIX)) {
		recipe.mix = godot::StringName(dictionary.get(KEY_MIX, godot::String()));
		if (recipe.mix.is_empty() || !read_share(dictionary, KEY_AMOUNT, recipe.amount, fault)) {
			if (fault.is_empty()) {
				fault = "has an empty mix";
			}
			return false;
		}
	}
	return !dictionary.has(KEY_ALPHA) || read_share(dictionary, KEY_ALPHA, recipe.alpha, fault);
}

godot::Dictionary bindings_of(const godot::Theme &theme) {
	const godot::Variant meta = theme.get_meta(GubbinsUiTheme::ROLES_META, godot::Dictionary());
	return meta.get_type() == godot::Variant::DICTIONARY ? godot::Dictionary(meta) : godot::Dictionary();
}

} // namespace

void GubbinsUiTheme::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("paint", "source", "host"), &GubbinsUiTheme::paint);
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("faults", "source"), &GubbinsUiTheme::faults);
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("roles", "source"), &GubbinsUiTheme::roles);
}

const char *GubbinsUiTheme::badge_type(PaletteRole role) {
	switch (role) {
		case ROLE_BAD:
			return "GubbinsBadgeBad";
		case ROLE_WARNING:
			return "GubbinsBadgeWarning";
		case ROLE_GOOD:
			return "GubbinsBadgeGood";
		case ROLE_ACCENT:
			return "GubbinsBadgeAccent";
		default:
			return "GubbinsBadgeMuted";
	}
}

godot::Ref<godot::Theme> GubbinsUiTheme::paint(const godot::Ref<godot::Theme> &source,
		const godot::Ref<GubbinsHost> &host) {
	if (source.is_null()) {
		return godot::Ref<godot::Theme>();
	}
	const godot::Ref<GubbinsHost> painter = host.is_valid() ? host : GubbinsHost::get_installed();
	// Deep: each style box the bindings paint is the copy's own, never the source's.
	const godot::Ref<godot::Theme> painted = source->duplicate(true);
	const godot::Dictionary bindings = bindings_of(**source);
	const godot::Array keys = bindings.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		const godot::String key = keys[index];
		Binding binding;
		Recipe recipe;
		godot::String fault;
		if (!read_binding(**source, key, binding, fault) || !read_recipe(bindings[keys[index]], recipe, fault)) {
			godot::UtilityFunctions::push_error("GubbinsUiTheme: the binding ", key, " ", fault, ".");
			continue;
		}
		godot::Color colour = painter->colour(recipe.role);
		if (!recipe.mix.is_empty()) {
			colour = colour.lerp(painter->colour(recipe.mix), static_cast<float>(recipe.amount));
		}
		if (recipe.alpha >= 0.0) {
			colour.a = static_cast<float>(recipe.alpha);
		}
		if (binding.property.is_empty()) {
			painted->set_color(binding.name, binding.type, colour);
		} else {
			painted->get_stylebox(binding.name, binding.type)->set(binding.property, colour);
		}
	}
	return painted;
}

godot::PackedStringArray GubbinsUiTheme::faults(const godot::Ref<godot::Theme> &source) {
	godot::PackedStringArray found;
	if (source.is_null()) {
		return found;
	}
	const godot::Dictionary bindings = bindings_of(**source);
	const godot::Array keys = bindings.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		const godot::String key = keys[index];
		Binding binding;
		Recipe recipe;
		godot::String fault;
		if (!read_binding(**source, key, binding, fault) || !read_recipe(bindings[keys[index]], recipe, fault)) {
			found.push_back(key + godot::String(" ") + fault);
		}
	}
	return found;
}

godot::PackedStringArray GubbinsUiTheme::roles(const godot::Ref<godot::Theme> &source) {
	godot::PackedStringArray named;
	if (source.is_null()) {
		return named;
	}
	const godot::Array recipes = bindings_of(**source).values();
	for (int64_t index = 0; index < recipes.size(); ++index) {
		Recipe recipe;
		godot::String fault;
		if (!read_recipe(recipes[index], recipe, fault)) {
			continue;
		}
		for (const godot::StringName &role : { recipe.role, recipe.mix }) {
			if (!role.is_empty() && !named.has(role)) {
				named.push_back(role);
			}
		}
	}
	return named;
}

} // namespace gubbins
