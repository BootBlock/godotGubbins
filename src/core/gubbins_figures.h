#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_source.h"

namespace gubbins {

/// The figures the suite can show, by id: the parts of a frame and their statistics (`frame.mean`, `work.low_1`), the
/// engine's counters (`draw_calls`, `video_memory`), the machine's memory, the graphs (`graph.frame`), the headings
/// (`heading.timing`), and the rows of every source a game registers (`<key>/<row id>`). A layout, a pin or a rule names
/// a figure by its id.
class GubbinsFigures : public godot::Object {
	GDCLASS(GubbinsFigures, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Every figure id there is.
	static godot::PackedStringArray get_ids();
	/// Whether `id` names a figure.
	static bool has(const godot::String &id);
	/// What `id` names, in the player's language: `kind` (`value`, `graph` or `heading`), `label`, `tooltip`, `unit`
	/// (a `GubbinsRowSpec.Unit`) and `budget` (the budget figure, or empty); empty for an id no one knows.
	static godot::Dictionary describe(const godot::String &id);

	/// Makes the rows of `source` figures named `<key>/<row id>`, in place of any source registered under `key`.
	static void register_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source);
	static void unregister_source(const godot::StringName &key);
};

} // namespace gubbins
