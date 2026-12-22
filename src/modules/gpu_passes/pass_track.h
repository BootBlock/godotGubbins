#pragma once

#include <vector>

#include "core/gpu_pass_track.h"
#include "core/logic/listener_list.h"
#include "modules/gpu_passes/mark_feed.h"

namespace gubbins::gpu_passes {

/// Gives a capture each run of each pass (`GpuPassTrack`): while a listener is held it holds the mark feed and reads each
/// frame's marks into spans. Main thread only.
class PassTrack : public GpuPassTrack, public GpuFrameListener {
public:
	/// The module's track.
	static PassTrack &shared();

	bool hold(GpuPassListener &listener) override;
	void release(GpuPassListener &listener) override;
	std::vector<std::string> names() const override;
	/// Lets every listener go; the module calls it as the library unloads.
	void shut_down();

	void gpu_frame(const GpuFrame &frame) override;
	void gpu_frames_lost() override {}

private:
	MarkReader reader_;
	logic::ListenerList<GpuPassListener> listeners_;
	std::vector<GpuPassListener *> held_;
	/// The frame's spans as the listeners are told of them, reused from frame to frame.
	std::vector<GpuPassSpan> spans_;
};

} // namespace gubbins::gpu_passes
