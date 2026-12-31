#include "core/gubbins_ui_theme.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/texture2d.hpp>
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

constexpr const char *KEY_ROLE = "role";
constexpr const char *KEY_MIX = "mix";
constexpr const char *KEY_AMOUNT = "amount";
constexpr const char *KEY_LIFT = "lift";
constexpr const char *KEY_ALPHA = "alpha";
constexpr const char *KEY_LIGHT = "light";
constexpr const char *KEY_HIGH_CONTRAST = "high_contrast";

/// The keys a recipe or one of its variants may hold.
constexpr std::array<const char *, 5> COLOUR_KEYS{ KEY_ROLE, KEY_MIX, KEY_AMOUNT, KEY_LIFT, KEY_ALPHA };
/// The variants of a recipe, in the order they apply.
constexpr std::array<const char *, 2> VARIANT_KEYS{ KEY_LIGHT, KEY_HIGH_CONTRAST };

/// What a binding names: a colour item, a colour of a style box, or an icon (tinted).
enum class Target : std::uint8_t { COLOUR, STYLE, ICON };

/// One colour of a theme a binding names.
struct Binding {
	Target target = Target::COLOUR;
	godot::StringName type;
	godot::StringName name;
	/// The style box's colour property, or empty for a colour item or an icon.
	godot::StringName property;
};

/// One binding's recipe, as it reads for one kind of palette.
struct Recipe {
	godot::StringName role;
	godot::StringName mix;
	double amount = 0.0;
	/// How far towards the lift target (white on a light palette, `text` on a dark one); below 0 for none.
	double lift = -1.0;
	double alpha = -1.0;
};

/// Reads `key` as a colour of `theme`: false, with `fault` said, when it names none.
bool read_binding(const godot::Theme &theme, const godot::String &key, Binding &binding, godot::String &fault) {
	const godot::PackedStringArray parts = key.split("/");
	if (parts.size() != 3 || parts[0].is_empty() || parts[2].is_empty()) {
		fault = "is not Type/colors/name, Type/icons/name or Type/styles/name:property";
		return false;
	}
	binding.type = parts[0];
	if (parts[1] == "colors") {
		binding.target = Target::COLOUR;
		binding.name = parts[2];
		if (!theme.has_color(binding.name, binding.type)) {
			fault = "names no colour of the theme";
			return false;
		}
		return true;
	}
	if (parts[1] == "icons") {
		binding.target = Target::ICON;
		binding.name = parts[2];
		if (!theme.has_icon(binding.name, binding.type)) {
			fault = "names no icon of the theme";
			return false;
		}
		return true;
	}
	if (parts[1] != "styles") {
		fault = "binds neither a colour (colors), an icon (icons) nor a style box (styles)";
		return false;
	}
	const godot::PackedStringArray style = parts[2].split(":");
	if (style.size() != 2 || style[0].is_empty() || style[1].is_empty()) {
		fault = "names a style box without the colour property to paint (Type/styles/name:property)";
		return false;
	}
	binding.target = Target::STYLE;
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

/// Whether `dictionary` holds only the keys a recipe's colour takes (and, when `variants`, its variants).
bool known_keys(const godot::Dictionary &dictionary, bool variants, godot::String &fault) {
	const godot::Array keys = dictionary.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		const godot::String key = keys[index];
		const bool colour_key = std::find_if(COLOUR_KEYS.begin(), COLOUR_KEYS.end(),
										[&key](const char *known) { return key == known; }) != COLOUR_KEYS.end();
		const bool variant_key = variants && std::find_if(VARIANT_KEYS.begin(), VARIANT_KEYS.end(),
														 [&key](const char *known) { return key == known; }) !=
						VARIANT_KEYS.end();
		if (!colour_key && !variant_key) {
			fault = (variants ? "has a recipe key it does not know: " : "has a variant key it does not know: ") + key;
			return false;
		}
	}
	return true;
}

/// Checks that `recipe`'s variants are dictionaries of colour keys, and that each either names `role` (and replaces
/// the colour whole) or names only `alpha`.
bool check_variants(const godot::Dictionary &recipe, godot::String &fault) {
	for (const char *variant_key : VARIANT_KEYS) {
		if (!recipe.has(variant_key)) {
			continue;
		}
		const godot::Variant value = recipe[variant_key];
		if (value.get_type() != godot::Variant::DICTIONARY) {
			fault = godot::String("has a ") + variant_key + " variant that is not a Dictionary";
			return false;
		}
		const godot::Dictionary variant = value;
		if (!known_keys(variant, false, fault)) {
			return false;
		}
		const bool names_colour = variant.has(KEY_MIX) || variant.has(KEY_AMOUNT) || variant.has(KEY_LIFT);
		if (names_colour && !variant.has(KEY_ROLE)) {
			fault = godot::String("has a ") + variant_key + " variant with a mix or a lift but no role";
			return false;
		}
	}
	return true;
}

/// `recipe` as it reads for a palette that is `light` and `high_contrast`: its own keys, with each variant that applies
/// laid over them in turn. A variant that names `role` replaces the colour (its role, mix, amount and lift) whole; one
/// that names only `alpha` changes only the alpha.
godot::Dictionary resolved(const godot::Dictionary &recipe, bool light, bool high_contrast) {
	godot::Dictionary out;
	for (const char *key : COLOUR_KEYS) {
		if (recipe.has(key)) {
			out[key] = recipe[key];
		}
	}
	const std::array<bool, VARIANT_KEYS.size()> applies{ light, high_contrast };
	for (std::size_t index = 0; index < VARIANT_KEYS.size(); ++index) {
		if (!applies[index] || !recipe.has(VARIANT_KEYS[index])) {
			continue;
		}
		const godot::Variant value = recipe[VARIANT_KEYS[index]];
		if (value.get_type() != godot::Variant::DICTIONARY) {
			continue;
		}
		const godot::Dictionary variant = value;
		if (variant.has(KEY_ROLE)) {
			for (const char *key : { KEY_ROLE, KEY_MIX, KEY_AMOUNT, KEY_LIFT }) {
				out.erase(key);
			}
		}
		out.merge(variant, true);
	}
	return out;
}

/// Reads the colour keys of `dictionary` (a recipe resolved for one kind of palette): false, with `fault` said, when
/// they do not make one.
bool read_fields(const godot::Dictionary &dictionary, Recipe &recipe, godot::String &fault) {
	recipe.role = godot::StringName(dictionary.get(KEY_ROLE, godot::String()));
	if (recipe.role.is_empty()) {
		fault = "has a recipe with no role";
		return false;
	}
	if (dictionary.has(KEY_MIX) != dictionary.has(KEY_AMOUNT)) {
		fault = "has a mix without an amount, or an amount without a mix";
		return false;
	}
	if (dictionary.has(KEY_MIX) && dictionary.has(KEY_LIFT)) {
		fault = "has both a mix and a lift";
		return false;
	}
	if (dictionary.has(KEY_MIX)) {
		recipe.mix = godot::StringName(dictionary.get(KEY_MIX, godot::String()));
		if (recipe.mix.is_empty()) {
			fault = "has an empty mix";
			return false;
		}
		if (!read_share(dictionary, KEY_AMOUNT, recipe.amount, fault)) {
			return false;
		}
	}
	if (dictionary.has(KEY_LIFT) && !read_share(dictionary, KEY_LIFT, recipe.lift, fault)) {
		return false;
	}
	return !dictionary.has(KEY_ALPHA) || read_share(dictionary, KEY_ALPHA, recipe.alpha, fault);
}

/// Reads `value` as a recipe for a palette that is `light` and `high_contrast`: false, with `fault` said, when it is
/// not one.
bool read_recipe(const godot::Variant &value, bool light, bool high_contrast, Recipe &recipe, godot::String &fault) {
	if (value.get_type() != godot::Variant::DICTIONARY) {
		fault = "has a recipe that is not a Dictionary";
		return false;
	}
	const godot::Dictionary dictionary = value;
	return known_keys(dictionary, true, fault) && check_variants(dictionary, fault) &&
			read_fields(resolved(dictionary, light, high_contrast), recipe, fault);
}

/// Reads `value` as a recipe for every kind of palette: false, with `fault` said (and the kind it fails for), when it
/// is not one for any of them.
bool read_every_kind(const godot::Variant &value, godot::String &fault) {
	static constexpr std::array<std::array<bool, 2>, 4> KINDS{ { { false, false }, { true, false }, { false, true },
			{ true, true } } };
	static constexpr std::array<const char *, 4> KIND_NAMES{ "", " (on a light palette)", " (on a high-contrast palette)",
		" (on a light high-contrast palette)" };
	for (std::size_t kind = 0; kind < KINDS.size(); ++kind) {
		Recipe recipe;
		if (!read_recipe(value, KINDS[kind][0], KINDS[kind][1], recipe, fault)) {
			fault += KIND_NAMES[kind];
			return false;
		}
	}
	return true;
}

godot::Dictionary bindings_of(const godot::Theme &theme) {
	const godot::Variant meta = theme.get_meta(GubbinsUiTheme::ROLES_META, godot::Dictionary());
	return meta.get_type() == godot::Variant::DICTIONARY ? godot::Dictionary(meta) : godot::Dictionary();
}

/// The relative luminance of `colour` (WCAG): its channels taken from sRGB to linear light, then weighted.
float luminance_of(const godot::Color &colour) {
	return colour.srgb_to_linear().get_luminance();
}

bool light_palette(const std::array<godot::Color, ROLE_MAX> &colours) {
	return luminance_of(colours[ROLE_BACKGROUND]) > GubbinsUiTheme::LIGHT_LUMINANCE;
}

bool high_contrast_palette(const std::array<godot::Color, ROLE_MAX> &colours) {
	const float background = luminance_of(colours[ROLE_BACKGROUND]);
	const float text = luminance_of(colours[ROLE_TEXT]);
	return (std::max(background, text) + 0.05f) / (std::min(background, text) + 0.05f) >=
			GubbinsUiTheme::HIGH_CONTRAST_RATIO;
}

/// `source` (drawn white, as the suite's icons are) in `colour`: its alpha kept as the shape, scaled by the colour's.
/// `source` itself where it gives no image (as with no renderer).
godot::Ref<godot::Texture2D> tinted(const godot::Ref<godot::Texture2D> &source, const godot::Color &colour) {
	if (source.is_null()) {
		return source;
	}
	const godot::Ref<godot::Image> read = source->get_image();
	if (read.is_null() || read->is_empty()) {
		return source;
	}
	// A copy: an image a texture gives may be its own.
	godot::Ref<godot::Image> image;
	image.instantiate();
	image->copy_from(read);
	if (image->is_compressed() && image->decompress() != godot::OK) {
		return source;
	}
	image->clear_mipmaps();
	image->convert(godot::Image::FORMAT_RGBA8);
	const int32_t width = image->get_width();
	const int32_t height = image->get_height();
	for (int32_t y = 0; y < height; ++y) {
		for (int32_t x = 0; x < width; ++x) {
			const float shape = image->get_pixel(x, y).a;
			image->set_pixel(x, y, godot::Color(colour.r, colour.g, colour.b, shape * colour.a));
		}
	}
	return godot::ImageTexture::create_from_image(image);
}

} // namespace

void GubbinsUiTheme::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("paint", "source", "host"), &GubbinsUiTheme::paint);
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("faults", "source"), &GubbinsUiTheme::faults);
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("roles", "source"), &GubbinsUiTheme::roles);
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("is_light", "host"), &GubbinsUiTheme::is_light);
	ClassDB::bind_static_method("GubbinsUiTheme", D_METHOD("is_high_contrast", "host"),
			&GubbinsUiTheme::is_high_contrast);
}

void GubbinsUiTheme::warn_gone(const godot::String &option) {
	static godot::PackedStringArray said;
	if (!said.has(option)) {
		said.push_back(option);
		const godot::String warning = godot::String("{option} does nothing now: Redline and Pitwall have only their own "
													"theme. Remove it. For another of their palettes, set "
													"GubbinsHost.colour_scheme to SCHEME_DARK, SCHEME_LIGHT or "
													"SCHEME_HIGH_CONTRAST.")
											  .replace("{option}", option);
		WARN_PRINT(warning);
	}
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

bool GubbinsUiTheme::is_light(const godot::Ref<GubbinsHost> &host) {
	return light_palette((host.is_valid() ? host : GubbinsHost::get_installed())->role_colours());
}

bool GubbinsUiTheme::is_high_contrast(const godot::Ref<GubbinsHost> &host) {
	return high_contrast_palette((host.is_valid() ? host : GubbinsHost::get_installed())->role_colours());
}

godot::Ref<godot::Theme> GubbinsUiTheme::paint(const godot::Ref<godot::Theme> &source,
		const godot::Ref<GubbinsHost> &host) {
	if (source.is_null()) {
		return godot::Ref<godot::Theme>();
	}
	const godot::Ref<GubbinsHost> painter = host.is_valid() ? host : GubbinsHost::get_installed();
	const std::array<godot::Color, ROLE_MAX> colours = painter->role_colours();
	const bool light = light_palette(colours);
	const bool high_contrast = high_contrast_palette(colours);
	// A raised surface is lighter: towards white on a light palette, towards its text on a dark one.
	const godot::Color lift_target = light ? godot::Color(1.0f, 1.0f, 1.0f, 1.0f) : colours[ROLE_TEXT];
	// Deep: each style box the bindings paint is the copy's own, never the source's.
	const godot::Ref<godot::Theme> painted = source->duplicate(true);
	const godot::Dictionary bindings = bindings_of(**source);
	const godot::Array keys = bindings.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		const godot::String key = keys[index];
		Binding binding;
		Recipe recipe;
		godot::String fault;
		if (!read_binding(**source, key, binding, fault) ||
				!read_recipe(bindings[keys[index]], light, high_contrast, recipe, fault)) {
			godot::UtilityFunctions::push_error("GubbinsUiTheme: the binding ", key, " ", fault, ".");
			continue;
		}
		godot::Color colour = painter->colour(recipe.role);
		if (!recipe.mix.is_empty()) {
			colour = colour.lerp(painter->colour(recipe.mix), static_cast<float>(recipe.amount));
		}
		if (recipe.lift >= 0.0) {
			colour = colour.lerp(lift_target, static_cast<float>(recipe.lift));
		}
		if (recipe.alpha >= 0.0) {
			colour.a = static_cast<float>(recipe.alpha);
		}
		switch (binding.target) {
			case Target::COLOUR:
				painted->set_color(binding.name, binding.type, colour);
				break;
			case Target::STYLE:
				painted->get_stylebox(binding.name, binding.type)->set(binding.property, colour);
				break;
			case Target::ICON:
				painted->set_icon(binding.name, binding.type,
						tinted(source->get_icon(binding.name, binding.type), colour));
				break;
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
		godot::String fault;
		if (!read_binding(**source, key, binding, fault) || !read_every_kind(bindings[keys[index]], fault)) {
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
	const auto name = [&named](const godot::Dictionary &recipe) {
		for (const char *key : { KEY_ROLE, KEY_MIX }) {
			const godot::Variant role = recipe.get(key, godot::Variant());
			if (role.get_type() != godot::Variant::STRING && role.get_type() != godot::Variant::STRING_NAME) {
				continue;
			}
			const godot::String text = role;
			if (!text.is_empty() && !named.has(text)) {
				named.push_back(text);
			}
		}
	};
	const godot::Array recipes = bindings_of(**source).values();
	for (int64_t index = 0; index < recipes.size(); ++index) {
		godot::String fault;
		if (!read_every_kind(recipes[index], fault)) {
			continue;
		}
		const godot::Dictionary recipe = recipes[index];
		name(recipe);
		for (const char *variant : VARIANT_KEYS) {
			if (recipe.has(variant)) {
				name(godot::Dictionary(recipe[variant]));
			}
		}
	}
	return named;
}

} // namespace gubbins
