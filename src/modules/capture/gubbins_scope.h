#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "modules/capture/scope_calls.h"

namespace gubbins {

/// Cost scopes: a native timer around a block of a game's code, its time and calls a frame shown on a Redline board
/// (`scope.<name>`, `scope.<name>.calls`), read by a Diagnose trigger, and kept by a capture with every span.
///
///     GubbinsScope.begin(&"ai.think")
///     ...
///     GubbinsScope.end()
///
/// Scopes nest, on any thread; one thread's scopes end in the reverse order they began. A scope records only while
/// something holds the recording (a capture, a board or rule that reads a scope figure); otherwise, past the engine's
/// call of the bound method, it costs one branch.
/// A name is a `StringName`, interned once. Faults never stop the game: an end with no scope open, a scope still open
/// on the main thread as a frame ends, too many names, scopes or threads are counted (`get_faults`) and reported once.
/// Native code outside godotGubbins calls the same two methods through `addons/gubbins/include/gubbins_scope.hpp`.
class GubbinsScope : public godot::Object {
	GDCLASS(GubbinsScope, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Opens the scope `name` on the calling thread.
	static void begin(const godot::StringName &name) { capture::begin_scope(name); }
	/// Closes the innermost scope open on the calling thread.
	static void end() { capture::end_scope(); }

	/// Whether scopes record now.
	static bool is_recording() { return capture::recording.load(std::memory_order_relaxed); }
	/// Every scope name interned so far (empty with the capture module off).
	static godot::PackedStringArray get_names();
	/// The faults counted so far (`ScopeRecorder::faults`): empty with the capture module off.
	static godot::Dictionary get_faults();
	/// Whether the native helper (`gubbins_scope.hpp`) finds the two methods on this engine: false means a helper of
	/// another version.
	static bool is_native_helper_bound();
};

} // namespace gubbins
