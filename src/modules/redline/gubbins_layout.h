#pragma once

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace gubbins {

/// One tab of a panel: its title and the figures it shows, top to bottom, by id (`GubbinsFigures`): values, graphs
/// and headings. An id no one knows is shown as such, so a typo is seen rather than lost.
class GubbinsLayoutTab : public godot::Resource {
	GDCLASS(GubbinsLayoutTab, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_title_key(const godot::StringName &key);
	godot::StringName get_title_key() const { return title_key_; }
	void set_items(const godot::PackedStringArray &items);
	godot::PackedStringArray get_items() const { return items_; }

private:
	godot::StringName title_key_;
	godot::PackedStringArray items_;
};

/// What a panel shows: its tabs, in order. The shipped presets are `.tres` files under `addons/gubbins/layouts/`.
class GubbinsLayout : public godot::Resource {
	GDCLASS(GubbinsLayout, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// The preset a panel shows when it is given none.
	static constexpr const char *DEFAULT_PATH = "res://addons/gubbins/layouts/full.tres";

	void set_tabs(const godot::TypedArray<GubbinsLayoutTab> &tabs);
	godot::TypedArray<GubbinsLayoutTab> get_tabs() const { return tabs_; }

private:
	godot::TypedArray<GubbinsLayoutTab> tabs_;
};

} // namespace gubbins
