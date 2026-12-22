#pragma once

#include <cstdint>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/logic/unused_limit.h"
#include "modules/gpu_passes/gubbins_gpu_pass_result.h"
#include "modules/gpu_passes/logic/pass_run.h"
#include "modules/gpu_passes/mark_feed.h"

namespace gubbins {

/// A bounded run that measures the GPU time of each pass, frame by frame, and emits `finished` with its result
/// (`GubbinsGpuPassResult`) once it is full or `stop` ends it.
///
/// `GubbinsGpuPasses.record` starts one on the game's own rendering device. A host with a device of its own makes one,
/// calls `begin` and gives it that device's marks with `add_frame`. Every call is the main thread's.
class GubbinsGpuPassRun : public godot::RefCounted {
	GDCLASS(GubbinsGpuPassRun, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The most frames a run holds: half an hour at 60 frames a second, and about a megabyte for each pass.
	static constexpr int64_t MAX_FRAMES = 100'000;

	~GubbinsGpuPassRun() override;

	/// Whether a run may have `frames` frames; an error says why not.
	static bool is_length(int64_t frames);

	/// Starts a run of `frames` frames after `warm_up`, which the host feeds: true when it records, false with the
	/// module off or while it records already.
	bool begin(int64_t frames, int64_t warm_up);
	/// Adds the frame `number` (one more for each frame): each timestamp's name and its GPU time in nanoseconds, in the
	/// order written. True when the run took it; false once it is full, for a number it has met, or while it does not
	/// record a host's frames.
	bool add_frame(int64_t number, const godot::PackedStringArray &names, const godot::PackedInt64Array &gpu_nsec);
	/// Ends it with the frames it holds: no frame is added from now on, and `finished` comes later in the frame. Nothing
	/// where it does not record.
	void stop();

	bool is_recording() const { return state_ == State::RECORDING; }
	/// The frames it holds, the warm-up not among them.
	int64_t get_frame_count() const { return static_cast<int64_t>(measured_.run.frames()); }
	/// Its result, null until it has finished.
	godot::Ref<GubbinsGpuPassResult> get_result() const { return result_; }

	/// What the host says of the run (the scene, the level, the commit, the graphics adapter): written into the result as
	/// it is when the run ends.
	void set_conditions(const godot::Dictionary &conditions) { conditions_ = conditions; }
	godot::Dictionary get_conditions() const { return conditions_; }

	/// Native: starts it on the game's rendering device. It always emits `finished`, on a later frame, with the reason
	/// where it cannot measure. It keeps itself until then, so a script may await it and hold nothing.
	void record(int64_t frames, int64_t warm_up);
	/// Native: ends it now with the frames it holds, for `reason`, which its result gives where it holds none; nothing
	/// where it does not record.
	void give_up(GubbinsGpuPassResult::Reason reason);
	/// Native: lets every run that records go, with no signal; the module calls it as the library unloads.
	static void drop_all();

private:
	enum class State : std::uint8_t {
		IDLE,
		RECORDING,
		/// Full, stopped or unable to start; `finish` is on its way.
		ENDING,
	};

	/// Its place among the feed's listeners.
	class Listener : public gpu_passes::GpuFrameListener {
	public:
		explicit Listener(GubbinsGpuPassRun &run) : run_(&run) {}
		void gpu_frame(const gpu_passes::GpuFrame &frame) override;
		void gpu_frames_lost() override;

	private:
		GubbinsGpuPassRun *run_;
	};

	void prepare(int64_t frames, int64_t warm_up);
	bool take(const gpu_passes::GpuFrame &frame);
	/// Ends it after the call that filled or stopped it, never inside the feed's own telling, so a script that stops a
	/// run may await it next.
	void finish_later();
	static void finish_deferred(uint64_t run_id);
	void finish();

	Listener listener_{ *this };
	State state_ = State::IDLE;
	/// Whether the game's device feeds it, rather than the host.
	bool live_ = false;
	GubbinsGpuPassResult::Measured measured_;
	gpu_passes::MarkReader reader_;
	gpu_passes::GpuFrame fed_;
	/// How long the game's own frames were drawn with the headset not in use.
	logic::UnusedLimit unused_;
	godot::Dictionary conditions_;
	godot::Ref<GubbinsGpuPassResult> result_;
};

} // namespace gubbins
