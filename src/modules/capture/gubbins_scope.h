#pragma once

#include <cstdint>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "modules/capture/scope_calls.h"

namespace gubbins {

/// Cost scopes: a native timer around a block of a game's code, its time and calls a frame shown on a Redline board
/// (`scope.<name>`, `scope.<name>.own`, `scope.<name>.calls`), read by a Diagnose trigger, and kept by a capture with every span.
///
///     GubbinsScope.begin(&"ai.think")
///     ...
///     GubbinsScope.end()
///
/// A scope may note what it worked on, which the note figures read (`scope.<name>.unseen`, `.unchanged`, `.elements`,
/// `.scaling`): the object it works for (`begin_for`), how many elements (`elements`) and what it came to (`end_with`).
///
/// Scopes nest, on any thread; one thread's scopes end in the reverse order they began. A scope records only while
/// something holds the recording (a capture, a board or rule that reads a scope figure); otherwise, past the engine's
/// call of the bound method, it costs one branch.
/// A name is a `StringName`, interned once. Faults never stop the game: an end with no scope open, a scope still open
/// on the main thread as a frame ends, too many names, scopes, threads or notes are counted (`get_faults`) and reported
/// once. Native code outside godotGubbins calls the same methods through `addons/gubbins/include/gubbins_scope.hpp`.
class GubbinsScope : public godot::Object {
	GDCLASS(GubbinsScope, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Opens the scope `name` on the calling thread.
	static void begin(const godot::StringName &name) { capture::begin_scope(name); }
	/// Opens the scope `name` on the calling thread, working for `subject` (null for none), so its calls for an object no
	/// one sees are told apart. Only the object's instance id is kept.
	static void begin_for(const godot::StringName &name, godot::Object *subject) {
		capture::begin_scope_for(name, subject);
	}
	/// Notes that the innermost scope open on the calling thread works on `count` elements (the last count stands).
	static void elements(int64_t count) { capture::scope_elements(count); }
	/// Closes the innermost scope open on the calling thread.
	static void end() { capture::end_scope(); }
	/// Closes the innermost scope open on the calling thread, noting `result` by its hash (`Variant.hash`, on this thread,
	/// after the scope's time is taken), so a call that came to what it came to last time is told apart.
	static void end_with(const godot::Variant &result) { capture::end_scope_with(result); }
	/// As `end_with`, for a caller with a hash of its own result: native code, which makes no `Variant` for it.
	static void end_with_hash(int64_t result_hash) { capture::end_scope_with_hash(result_hash); }

	/// Whether scopes record now.
	static bool is_recording() { return capture::recording.load(std::memory_order_relaxed); }
	/// Every scope name interned so far (empty with the capture module off).
	static godot::PackedStringArray get_names();
	/// The faults counted so far (`ScopeRecorder::faults`): empty with the capture module off.
	static godot::Dictionary get_faults();
	/// Whether the native helper (`gubbins_scope.hpp`) finds its methods on this engine: false means a helper of
	/// another version.
	static bool is_native_helper_bound();
};

} // namespace gubbins
