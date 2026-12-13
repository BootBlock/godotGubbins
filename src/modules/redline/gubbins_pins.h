#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// The figures pinned to the overlay, by id, in order. A panel pins and unpins a row (a right click), the overlay
/// shows the pins, and both follow the one set they share: `get_shared()`, kept for the player in `SAVE_PATH` and
/// seeded from the shipped `DEFAULT_PATH`.
class GubbinsPins : public godot::Resource {
	GDCLASS(GubbinsPins, godot::Resource)

protected:
	static void _bind_methods();

public:
	static constexpr const char *SAVE_PATH = "user://gubbins/pins.tres";
	static constexpr const char *DEFAULT_PATH = "res://addons/gubbins/layouts/default_pins.tres";

	void set_ids(const godot::PackedStringArray &ids);
	godot::PackedStringArray get_ids() const { return ids_; }

	bool has(const godot::String &id) const { return ids_.has(id); }
	/// Pins `id` at the end, or unpins it; returns whether it is pinned now.
	bool toggle(const godot::String &id);

	/// The set the panel and the overlay share, loaded on first use from the player's file, else the shipped default.
	static godot::Ref<GubbinsPins> get_shared();
	/// Writes the shared set to the player's file.
	static godot::Error save_shared();
	/// Lets the shared set go; the library calls it as it unloads.
	static void free_shared();

private:
	godot::PackedStringArray ids_;
	static godot::Ref<GubbinsPins> shared_;
};

} // namespace gubbins
