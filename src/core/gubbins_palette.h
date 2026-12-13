#pragma once

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace gubbins {

/// A theme's colours: a colour for each named role (`text`, `good`, `warning`, `bad`, `graph_line` and the rest of the
/// suite's default palette, or a role of a project's own). It keeps only the roles it overrides; every other role reads
/// the suite's default, so the default palette has one authority (`default_palette.h`) and a theme names only what it
/// changes. The shipped themes are `.tres` files under `addons/gubbins/themes/`.
class GubbinsPalette : public godot::Resource {
	GDCLASS(GubbinsPalette, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// The roles this palette overrides, each a `StringName` to a `Color`.
	void set_colours(const godot::Dictionary &colours);
	godot::Dictionary get_colours() const { return colours_; }

	/// The colour of `role`: this palette's, or the suite's default.
	godot::Color get_colour(const godot::StringName &role) const;
	/// Whether this palette overrides `role`.
	bool has_colour(const godot::StringName &role) const { return colours_.has(role); }

	/// Every role of the suite's default palette.
	static godot::PackedStringArray get_default_roles();
	/// The suite's default colour of `role` (a magenta no theme uses for a role it does not know).
	static godot::Color default_colour(const godot::StringName &role);

private:
	godot::Dictionary colours_;
};

} // namespace gubbins
