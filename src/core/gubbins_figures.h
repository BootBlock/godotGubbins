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
/// host's budgets (`budget.frame_ms`), the graphs (`graph.frame`), the headings (`heading.timing`), the figures a
/// running module adds (Diagnose's "Bound by" verdict, `bound_by`, and its causes, `bound_by.gpu`, and the messages the
/// game prints, `log.per_second` and `log.per_frame`, with the functions that could print and do not,
/// `log.idle_hooks`; Capture's cost scopes, `scope.<name>`, `scope.<name>.calls` and their notes, and its hitch recorder's `hitches`; Counters' machine and process counters, `counter.<id>`; GPU passes'
/// times, `gpu_pass.<path>` and `gpu_renderer_pass.<path>`, and their table, `gpu_passes`), the rows of every source a
/// game registers (`<key>/<row id>`) and the project's custom monitors (by name). A layout, a pin or a rule names a
/// figure by its id.
class GubbinsFigures : public godot::Object {
	GDCLASS(GubbinsFigures, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Every figure id there is.
	static godot::PackedStringArray get_ids();
	/// Whether `id` names a figure now.
	static bool has(const godot::String &id);
	/// The module that adds the figure `id` while it runs, where it does not run now (switched off, or not built), as
	/// `diagnose` for `bound_by`: a layout or a pin that names such a figure leaves it out quietly. Empty for an id
	/// that names a figure now, and for one no one knows.
	static godot::String get_missing_module(const godot::String &id);
	/// What `id` names, in the player's language: `kind` (`value`, `graph`, `heading`, `text` or `table`), `label`, `tooltip`, `unit`
	/// (a `GubbinsRowSpec.Unit`) and `budget` (the budget figure, or empty); empty for an id no one knows.
	static godot::Dictionary describe(const godot::String &id);

	/// What `expression`, a figure's id or `slope(<id>, <window>)`, is called for a person, in the player's language, such
	/// as "Objects, change over 30 s"; the expression itself where it is anything else.
	static godot::String get_name_of(const godot::String &expression);
	/// `value` of `expression` as a person reads it, with its unit, such as "2.00 ms" or "0 a second".
	static godot::String write_value(const godot::String &expression, double value);

	/// Makes the rows of `source` figures named `<key>/<row id>`, in place of any source registered under `key`.
	static void register_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source);
	static void unregister_source(const godot::StringName &key);
};

} // namespace gubbins
