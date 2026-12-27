#pragma once

#include <cstdint>
#include <string_view>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/gpu_passes/logic/pass_run.h"
#include "modules/gpu_passes/logic/pass_table.h"

namespace gubbins {

/// What a run of `GubbinsGpuPassRun` measured: every sample of every pass, their statistics, and where and how it ran.
/// A time that is not known is null, with a reason, and never 0.
class GubbinsGpuPassResult : public godot::RefCounted {
	GDCLASS(GubbinsGpuPassResult, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// Why the result, or a part of it, has no value.
	enum Reason {
		REASON_AVAILABLE,
		REASON_MODULE_OFF,
		/// The renderer has no rendering device (headless, or the Compatibility renderer).
		REASON_NO_RENDERING_DEVICE,
		/// The run ended before it held a frame.
		REASON_NO_FRAMES,
		/// A frame of the run had no marks of the renderer's own passes.
		REASON_NO_RENDERER_MARKS,
		/// Every frame lost its timestamps to a read back from the GPU.
		REASON_MARKS_LOST,
		/// Nobody used the headset for the whole time a run waits for it.
		REASON_HEADSET_UNUSED,
	};

	/// How a run ended, before it is a result.
	struct Measured {
		gpu_passes::PassRun run;
		gpu_passes::PassTable table = gpu_passes::PassTable();
		gpu_passes::PassGrammar grammar;
		std::int64_t warm_up = 0;
		/// Whether it ended before it was full.
		bool stopped = false;
		/// Why it could not start or gave up, `REASON_AVAILABLE` for a run that filled or that its host stopped.
		Reason reason = REASON_AVAILABLE;
		/// The host's own account of the run, written as it is given.
		godot::Dictionary conditions;
	};

	/// The result of `measured`, with the environment and the settings in force now.
	static godot::Ref<GubbinsGpuPassResult> make(Measured measured);

	/// Native: `reason` in the player's language, empty for `REASON_AVAILABLE`.
	static godot::String reason_text(Reason reason);

	/// Native: why the run gave up before it was full, as the JSON names a reason; empty where it did not.
	std::string_view gave_up_for() const;

	/// Whether it holds a frame; `get_reason_code` and `get_reason` say why not.
	bool is_available() const { return reason() == REASON_AVAILABLE; }
	int64_t get_reason_code() const { return reason(); }
	/// The reason in the player's language, empty where it is available.
	godot::String get_reason() const;
	/// Whether every frame held the marks of the renderer's own passes. Without them the passes that name both ends are
	/// still known, and the renderer's passes, the frame's time and every share are not.
	bool has_renderer_passes() const { return measured_.run.has_renderer_marks(); }

	int64_t get_frame_count() const { return static_cast<int64_t>(measured_.run.frames()); }
	/// The frames drawn during the run whose marks it did not get.
	int64_t get_missed_frames() const { return static_cast<int64_t>(measured_.run.missed()); }

	/// Each pass that ran in a frame of the run, a `Dictionary`: `path` (its levels, parted by `/`), `renderer`,
	/// `known`, `unknown` and `absent` (counts of frames), `median_ms`, `p95_ms`, `p99_ms`, `worst_ms`, `mean_ms`,
	/// `share` (of the frames' GPU time, 0 to 1), `samples_ms` (a frame each, null where not known), and `states` (a
	/// letter a frame: `k` known, `u` unknown, `a` absent). A pass of the renderer's also has `own_samples_ms`, its
	/// time outside every pair of marks.
	godot::Array get_passes() const;
	/// The whole result, as `to_json` writes it.
	godot::Dictionary to_dictionary() const;
	/// The whole result as JSON. It names the hardware by class only; a host that wants more writes it in the run's
	/// `conditions`.
	godot::String to_json() const;

private:
	Reason reason() const;
	godot::Dictionary pass_entry(gpu_passes::PassId pass) const;

	Measured measured_;
	godot::Dictionary environment_;
	godot::Dictionary settings_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsGpuPassResult::Reason);
