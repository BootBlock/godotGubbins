#pragma once

#include <cstdint>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// The headset (the xr module): its frames as the game and the OpenXR runtime time them, its session, and whether the
/// engine applies the foveation the project asks for. Each figure is `xr.<id>`, recorded only while a board or a rule
/// holds one. A figure with no value says why, as a fixed reason (`Reason`) and a text in the player's language.
///
/// Nothing is measured unless the Project Setting `gubbins/xr/enabled` was on as the game started. The main thread.
class GubbinsXR : public godot::Object {
	GDCLASS(GubbinsXR, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Why a figure has no value. The same order and meaning as `xr::Reason` (asserted).
	enum Reason {
		REASON_AVAILABLE,
		REASON_MODULE_OFF,
		REASON_MEASURE_OFF,
		REASON_IN_EDITOR,
		REASON_OPENXR_OFF,
		REASON_NO_SESSION,
		REASON_NOT_FOCUSED,
		REASON_NOT_READ_YET,
		REASON_NO_REFRESH_RATE,
		REASON_NO_CLOCK,
		REASON_NOTHING_SUBMITTED,
	};

	/// What the engine makes of the foveation asked for. The same order and meaning as `xr::Foveation` (asserted).
	enum Foveation {
		FOVEATION_UNKNOWN = -1,
		FOVEATION_NOT_ASKED,
		FOVEATION_APPLIED,
		FOVEATION_ENGINE_PATTERN,
		FOVEATION_VIEWPORT_OFF,
		FOVEATION_RUNTIME_WITHOUT,
		FOVEATION_FORWARD_PLUS,
	};

	/// The id of every figure (`xr.wait` and the rest), whether or not the module runs.
	static godot::PackedStringArray get_ids();
	static bool is_available(const godot::String &id);
	/// The figure `id`'s value over the last second, or NAN where it has none. It has one only while a reader holds the
	/// headset, but for `xr.refresh` and `xr.interval`.
	static double get_value(const godot::String &id);
	/// Why the figure `id` has no value now, a `Reason`, or -1 for an id that is not a headset's.
	static int64_t get_reason_code(const godot::String &id);
	/// The reason's text in the player's language (empty where the figure has a value, or for an unknown id).
	static godot::String get_reason(const godot::String &id);

	/// Whether this run measures a headset: the library registered its OpenXR wrapper as the game started.
	static bool is_measuring();
	/// Whether a reader holds the headset, so its frames are recorded.
	static bool is_recording();
	/// The session's runtime, headset and settings in force; empty while no session runs.
	static godot::Dictionary get_session();
	/// Whether the foveation asked for applies, as Godot 4.8 decides it (the engine reports none of it).
	static Foveation get_foveation();
	/// The text of `get_foveation` in the player's language, with what to change; empty for `FOVEATION_UNKNOWN`.
	static godot::String get_foveation_text();
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsXR::Reason);
VARIANT_ENUM_CAST(gubbins::GubbinsXR::Foveation);
