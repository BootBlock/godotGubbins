#pragma once

#include <cstdint>
#include <memory>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gpu_pass_track.h"
#include "modules/capture/capture_counters.h"
#include "modules/capture/logic/capture_record.h"
#include "modules/capture/scope_recorder.h"

namespace gubbins {

/// A recording of the running game, frame by frame, for export (`GubbinsCaptureWriter`): each frame's parts from the
/// sampler's own record (frame, physics, process, draw and work), the counters a board reads (`get_counter_ids`), and
/// every cost scope span finished in it on any thread, with its thread.
///
/// `start` sizes its storage once, from `max_frames` and `max_spans` (the Project Settings `gubbins/capture/max_frames`,
/// 3600, and `gubbins/capture/max_spans`, 262144, by default), and holds the sampler, the probes its counters read and
/// the scopes' recording only while it records; the first frame it keeps is the first whole frame after it starts.
/// With `gpu_passes` set (the Project Setting `gubbins/capture/gpu_passes`, off by default) it also keeps each run of
/// each pass on the GPU, at most `max_spans` of them, where the gpu_passes module runs and the renderer has a rendering
/// device. The GPU's times come some frames late, so the last frames of a capture have none.
///
/// It never grows: when either is full it stops itself, emits `stopped` and says why (a warning, and
/// `get_stop_reason`); a frame whose spans do not fit is not kept, so every frame it keeps is whole. `stop` ends it at
/// once. Captures may record at once, each holding what it needs and keeping its own frames. With the capture module
/// off, `start` does nothing and answers false.
class GubbinsCapture : public godot::RefCounted {
	GDCLASS(GubbinsCapture, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	enum StopReason {
		STOP_NONE, ///< It records, or never has.
		STOP_ASKED, ///< `stop` ended it.
		STOP_FRAMES_FULL, ///< It holds `max_frames` frames.
		STOP_SPANS_FULL, ///< A frame's spans would have passed `max_spans`.
	};

	GubbinsCapture();
	~GubbinsCapture() override;

	/// Starts recording afresh (what it held before is let go): true when it records, false with the capture module
	/// off. A capture that records already goes on.
	bool start();
	/// Ends the recording now; nothing where it does not record.
	void stop();
	bool is_recording() const;

	void set_max_frames(int64_t frames);
	int64_t get_max_frames() const { return max_frames_; }
	void set_max_spans(int64_t spans);
	int64_t get_max_spans() const { return max_spans_; }

	/// Whether it keeps the GPU's passes too; set before `start`.
	void set_gpu_passes(bool keep);
	bool get_gpu_passes() const { return gpu_passes_; }

	int64_t get_frame_count() const;
	/// The frames whose passes on the GPU it kept, and those it had no room for.
	int64_t get_gpu_frame_count() const;
	int64_t get_dropped_gpu_frames() const;
	int64_t get_span_count() const;
	StopReason get_stop_reason() const;
	/// Spans the scopes' rings dropped while it recorded (a thread finished more in a frame than its ring holds).
	int64_t get_dropped_spans() const;
	/// Each scope name its spans have.
	godot::PackedStringArray get_scope_names() const;
	/// The calls of the scope `name` it kept, every frame and thread together.
	int64_t get_scope_calls(const godot::StringName &name) const;
	/// The name of each thread its spans ran on, the main thread first.
	godot::PackedStringArray get_threads() const;
	/// The counters each frame keeps, by figure id, in their order (`CaptureCounters::IDS`).
	static godot::PackedStringArray get_counter_ids();

	/// What it recorded, for an export to share while it writes: a later `start` records into a record of its own.
	std::shared_ptr<const capture::CaptureRecord> record() const { return record_; }

private:
	/// Its place among the recording's sinks.
	class Sink : public capture::ScopeSink {
	public:
		explicit Sink(GubbinsCapture &capture) : capture_(&capture) {}
		void scope_span(const capture::ScopeSpan &span, std::uint8_t thread) override;
		void scope_frame(const logic::FrameParts &frame, const logic::FrameMarks &marks,
				const capture::ScopeTotals &totals) override;

	private:
		GubbinsCapture *capture_;
	};

	class GpuListener : public GpuPassListener {
	public:
		explicit GpuListener(GubbinsCapture &capture) : capture_(&capture) {}
		void gpu_passes(std::int64_t written_usec, std::span<const GpuPassSpan> spans) override;

	private:
		GubbinsCapture *capture_;
	};

	/// Stops taking frames once its record has ended itself, and leaves letting go and saying so to `finish_full`, after
	/// the frame: never inside the sampler's own telling of it.
	void ended_itself();
	/// Lets go of what it holds and says why it stopped, unless `stop` did first.
	static void finish_full(uint64_t capture_id);
	/// Lets go of the sampler, the counters' probes and the scopes' recording.
	void release_holds();
	void announce_stop();

	Sink sink_{ *this };
	GpuListener gpu_listener_{ *this };
	std::shared_ptr<capture::CaptureRecord> record_;
	CaptureCounters counters_;
	int64_t max_frames_;
	int64_t max_spans_;
	uint64_t dropped_at_start_ = 0;
	uint64_t dropped_ = 0;
	bool gpu_passes_;
	bool holding_ = false;
	bool holding_gpu_ = false;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsCapture::StopReason);
