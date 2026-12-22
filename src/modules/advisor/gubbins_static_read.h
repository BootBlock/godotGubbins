#pragma once

#include <cstdint>
#include <memory>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/advisor/logic/static_read.h"

namespace gubbins {

/// What a GDScript file says of its own cost without being run: its functions and which run every frame, its loops, its
/// cost scopes, and the `static.*` marks over a range of its lines. Read with `read` from a script or `read_text` from
/// a source. An exported game holds no source, so a read there has the reason `REASON_SOURCE_UNAVAILABLE` and nothing
/// else: never a reading of what is not there.
class GubbinsStaticRead : public godot::RefCounted {
	GDCLASS(GubbinsStaticRead, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// Why there is no reading.
	enum Reason {
		REASON_NONE, ///< There is one.
		REASON_SOURCE_UNAVAILABLE, ///< The script has no source here, as in an exported game.
		REASON_NOT_GDSCRIPT, ///< There is no script, or it is in another language.
	};

	/// The reading of `script`'s source.
	static godot::Ref<GubbinsStaticRead> read(const godot::Ref<godot::Script> &script);
	/// The reading of the GDScript `source`.
	static godot::Ref<GubbinsStaticRead> read_text(const godot::String &source);

	Reason get_reason() const { return reason_; }
	/// Whether every string and bracket of the source closes, so nothing is guessed at.
	bool is_complete() const { return reason_ == REASON_NONE && read_->is_complete(); }
	/// Its functions: `name`, `owner` (an inner class, or empty), `first_line`, `last_line` and `per_frame`.
	godot::TypedArray<godot::Dictionary> get_functions() const;
	/// Its loops: `iterated`, `first_line`, `last_line`, `depth` (from 1) and `function`, the function's name.
	godot::TypedArray<godot::Dictionary> get_loops() const;
	/// Its cost scopes: `name` (empty where the script works it out), `name_text`, `subject`, `first_line`,
	/// `last_line`, `function`, `in_loop` and `closed`.
	godot::TypedArray<godot::Dictionary> get_scopes() const;
	/// The marks of the hot path on these lines (both included, from 1) and of what it calls in the script, by metric
	/// id (`static.untyped_in_loop`); empty with no reading. For the lines of a cost scope, those of the scopes inside
	/// it are left out, as its own time leaves them out.
	godot::Dictionary get_marks(int64_t first_line, int64_t last_line) const;

	/// Native: the reading, or null.
	const std::shared_ptr<const advisor::StaticRead> &reading() const { return read_; }

private:
	Reason reason_ = REASON_NOT_GDSCRIPT;
	std::shared_ptr<const advisor::StaticRead> read_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsStaticRead::Reason);
