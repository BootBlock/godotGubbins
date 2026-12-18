#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/capture/logic/hitch_log.h"

namespace gubbins {

/// A hitch the hitch recorder caught (`GubbinsHitchRecorder`): its frames, as a capture keeps them, so
/// `GubbinsCaptureWriter.write_hitch` exports them as CSV, JSON and a Chrome trace; and its summary: its peak frame (the
/// run's longest) and its time, its frame and work against the medians it was judged by, the frame's largest part, its
/// costliest scopes, the counters that changed over it (the pipeline compiles first), and the scene that was current.
/// It holds its frames for as long as it is held, whatever the recorder keeps.
class GubbinsHitch : public godot::RefCounted {
	GDCLASS(GubbinsHitch, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	GubbinsHitch() = default;
	GubbinsHitch(const capture::Hitch &hitch, const godot::String &scene_path);

	/// The sampler's count of frames timed at its peak frame.
	int64_t get_frame() const { return hitch_.summary.frame_number; }
	/// The sampler's count of frames timed at its run's first frame: the frame it was first judged a hitch in.
	int64_t get_first_frame() const { return hitch_.summary.first_frame_number; }
	/// Its peak frame's start, in seconds from the engine's start (`Time.get_ticks_usec`).
	double get_time_s() const;
	double get_frame_ms() const;
	double get_work_ms() const;
	double get_median_frame_ms() const { return hitch_.summary.median_frame_ms; }
	double get_median_work_ms() const { return hitch_.summary.median_work_ms; }
	/// Its peak frame's largest part: `physics`, `process`, `draw` or `wait`.
	godot::String get_largest_part() const;
	/// Its peak frame's costliest scopes, the costliest first: `name`, `ms` (every thread together) and `calls`.
	godot::Array get_top_scopes() const;
	/// The counters that changed over it, the pipeline compiles first: `id`, `before` and `after`.
	godot::Array get_counter_changes() const;
	/// The `res://` path of the scene that was current as it began (empty for none).
	godot::String get_scene_path() const { return scene_path_; }
	int64_t get_pre_roll_frames() const { return hitch_.summary.first; }
	int64_t get_run_frames() const { return hitch_.summary.run_frames; }
	int64_t get_post_roll_frames() const { return hitch_.summary.post_roll_frames; }
	int64_t get_frame_count() const;
	/// Spans of its run and post-roll not kept (past the spans a hitch keeps).
	int64_t get_dropped_spans() const { return hitch_.summary.dropped_spans; }
	/// Every figure above, by the getters' names less `get_`: what an export's summary says of it.
	godot::Dictionary to_dictionary() const;

	/// What it says of itself with its scopes named by `scope_names` (by id): an export's names, redacted.
	godot::Dictionary describe(const std::vector<std::string> &scope_names) const;
	/// Its top scopes, named by `scope_names`.
	godot::Array top_scopes(const std::vector<std::string> &scope_names) const;
	const capture::Hitch &hitch() const { return hitch_; }
	std::uint64_t serial() const { return hitch_.summary.serial; }

private:
	const capture::CapturedFrame *peak() const;

	capture::Hitch hitch_;
	godot::String scene_path_;
};

} // namespace gubbins
