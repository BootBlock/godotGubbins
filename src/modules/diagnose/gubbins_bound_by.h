#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/bound_by.h"

namespace gubbins {

/// "Bound by" for a script: what holds the frame rate back over a window of 2.5 seconds, judged from the figures a
/// caller feeds it, with the same rules and text the panel's "Bound by" row shows (`logic::BoundBy`). A game feeds it
/// to judge a run of its own (a benchmark, a fly-through) or to test its host's rules; the panel and the rules engine
/// feed their own from the sampler.
///
/// Feed it with `add` (each sample's means, in milliseconds), and once `is_due` call `judge` with the frame the budget
/// targets, the cap and the host's memory pressure, show `describe`, and `restart`. Host rows (`set_host_rows`) are a
/// game's own figures spent inside a part of the frame, such as a world streamer's time inside the process step:
/// where one is at least half the largest part, the verdict names it.
class GubbinsBoundBy : public godot::RefCounted {
	GDCLASS(GubbinsBoundBy, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// What holds the frame rate back. The same order as `logic::BoundCause`.
	enum Cause {
		CAUSE_NONE,
		CAUSE_CAPPED,
		CAUSE_GPU,
		CAUSE_MEMORY,
		CAUSE_VIDEO_MEMORY,
		CAUSE_PHYSICS,
		CAUSE_PROCESS,
		CAUSE_DRAW,
		CAUSE_WAITING,
		CAUSE_HOST,
	};

	static constexpr int64_t WINDOW_USEC = logic::BoundBy::WINDOW_USEC;

	/// Declares the host rows each `add` gives a value for: their labels (shown as they are) and the part of the frame
	/// each is spent inside (a `GubbinsRowSpec.FramePart`). Forgets the window.
	void set_host_rows(const godot::PackedStringArray &labels, const godot::PackedInt32Array &parts);

	/// Adds one sample's means, in milliseconds: the frame and its parts, the GPU's time (NAN where not measured) and
	/// one value a host row. The first sample after `restart` opens the window at `now_usec`.
	void add(int64_t now_usec, double frame_ms, double physics_ms, double process_ms, double draw_ms, double gpu_ms,
			const godot::PackedFloat64Array &host_ms);
	/// Whether the window has run its 2.5 seconds at `now_usec`.
	bool is_due(int64_t now_usec) const { return bound_.is_due(now_usec); }
	/// Forgets every sample and closes the window.
	void restart() { bound_.restart(); }

	/// What holds the frame rate back over the window, against a target frame of `target_frame_ms`, a cap of `cap_ms`
	/// (0 for none) and `memory_pressure`, as `GubbinsHost.memory_pressure` gives it (its shortfalls decide; its other
	/// figures are kept for `describe`).
	Cause judge(double target_frame_ms, double cap_ms, const godot::Dictionary &memory_pressure);
	/// The text that shows `cause` over the window, through the installed host's `translate`; `cap_ms` and `cap_name`
	/// as the cap was judged and is named.
	godot::String describe(Cause cause, double cap_ms, const godot::String &cap_name) const;

	/// The host row the last `judge` named, or -1.
	int64_t get_host_row() const;
	int64_t get_sample_count() const { return bound_.samples(); }
	double get_frame_ms() const { return bound_.frame_ms(); }
	double get_physics_ms() const { return bound_.physics_ms(); }
	double get_process_ms() const { return bound_.process_ms(); }
	double get_draw_ms() const { return bound_.draw_ms(); }
	double get_gpu_ms() const { return bound_.gpu_ms(); }
	double get_host_ms(int64_t row) const;

private:
	logic::BoundBy bound_;
	godot::PackedStringArray labels_;
	godot::PackedFloat64Array host_ms_;
	godot::Dictionary pressure_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsBoundBy::Cause);
