#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_source.h"

namespace gubbins {

/// The figures the suite can show, by id: the parts of a frame and their statistics (`frame.mean`, `work.low_1`), the
/// engine's counters (`draw_calls`, `video_memory`) and settings (`physics_interpolation`), the machine's memory, the
/// "Bound by" verdict (`bound_by`) and its causes (`bound_by.gpu`), the host's budgets (`budget.frame_ms`), the graphs
/// (`graph.frame`), the headings (`heading.timing`), the rows of every source a game registers (`<key>/<row id>`) and
/// the project's custom monitors (by name). A layout, a pin or a rule names a figure by its id.
class GubbinsFigures : public godot::Object {
	GDCLASS(GubbinsFigures, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Every figure id there is.
	static godot::PackedStringArray get_ids();
	/// Whether `id` names a figure.
	static bool has(const godot::String &id);
	/// What `id` names, in the player's language: `kind` (`value`, `graph`, `heading` or `text`), `label`, `tooltip`, `unit`
	/// (a `GubbinsRowSpec.Unit`) and `budget` (the budget figure, or empty); empty for an id no one knows.
	static godot::Dictionary describe(const godot::String &id);

	/// Makes the rows of `source` figures named `<key>/<row id>`, in place of any source registered under `key`.
	static void register_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source);
	static void unregister_source(const godot::StringName &key);
};

} // namespace gubbins
