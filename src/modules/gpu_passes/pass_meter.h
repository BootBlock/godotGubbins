#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_sampler.h"
#include "modules/gpu_passes/gubbins_gpu_pass_result.h"
#include "modules/gpu_passes/logic/pass_window.h"
#include "modules/gpu_passes/mark_feed.h"

namespace gubbins::gpu_passes {

/// The GPU time of each pass over the last frames, one for every reader of the pass figures: while one holds it, it
/// holds the mark feed and adds each frame to its window; with none it reads nothing and keeps nothing but the names of
/// the passes it met, so a catalogue of the figures lists them. Main thread only.
class PassMeter : public GpuFrameListener {
public:
	/// The frames the figures are of: those of the sampler's own window.
	static constexpr std::size_t WINDOW_FRAMES = static_cast<std::size_t>(GubbinsSampler::WINDOW_FRAMES);

	/// The module's meter.
	static PassMeter &shared();

	/// Holds it for a reader; the first starts it afresh.
	void hold();
	/// Lets go of one `hold`.
	void release();
	bool held() const { return holds_ > 0; }

	const PassWindow &window() const { return window_; }
	const PassTable &table() const { return reader_.table(); }
	/// The path of each pass it has met, by its id.
	const std::vector<godot::StringName> &paths() const { return paths_; }
	/// The pass at `path`, one of the renderer's own or not (a pass of each may have one path), while it is held and has
	/// met it.
	std::optional<PassId> find(const godot::StringName &path, bool renderer) const;

	/// Why it has no times, or `REASON_AVAILABLE` while it has some; `REASON_NO_FRAMES` while it waits for the first.
	GubbinsGpuPassResult::Reason reason() const;
	/// Whether the last frame held the renderer's own marks.
	bool has_renderer_marks() const { return reader_.table().has_renderer_marks(); }

	/// Lets go of the marks and of every name; the module calls it as the library unloads.
	void shut_down();

	void gpu_frame(const GpuFrame &frame) override;
	void gpu_frames_lost() override;

private:
	int holds_ = 0;
	bool lost_ = false;
	bool has_device_ = false;
	MarkReader reader_;
	PassWindow window_{ WINDOW_FRAMES };
	std::vector<godot::StringName> paths_;
};

} // namespace gubbins::gpu_passes
