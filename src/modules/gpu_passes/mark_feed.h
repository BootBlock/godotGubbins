#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/listener_list.h"
#include "modules/gpu_passes/logic/frame_queue.h"
#include "modules/gpu_passes/logic/pass_table.h"

namespace gubbins::gpu_passes {

/// The timestamps the rendering device read back for one frame, in the order they were written.
struct GpuFrame {
	/// The engine's number of the frame that read them back: one more each frame drawn, so it tells frames apart. The
	/// marks themselves are of a frame two or three before.
	std::uint64_t number = 0;
	std::vector<godot::String> names;
	std::vector<std::uint64_t> gpu_nsec;
};

/// Told of each frame's timestamps, on the main thread.
class GpuFrameListener {
public:
	virtual ~GpuFrameListener() = default;
	virtual void gpu_frame(const GpuFrame &frame) = 0;
};

/// Reads one frame's marks after another into a table of its own, which knows a name again by its place in the frame
/// before, so a frame like the last one turns no name into text.
class MarkReader {
public:
	explicit MarkReader(PassGrammar grammar = {}) : table_(std::move(grammar)) {}

	void read(const GpuFrame &frame);
	const PassTable &table() const { return table_; }

private:
	PassTable table_;
	std::vector<godot::String> names_;
	std::vector<Mark> marks_;
};

/// The one reader of the main rendering device's timestamps. While a listener is held it asks the render thread for
/// them once a frame drawn, as the frame begins, and tells its listeners on the main thread; with none it is connected
/// to nothing and asks for nothing. Every call is the main thread's.
///
/// The renderer marks its own passes only while the engine profiles the GPU. Where it does not, and a debugger is
/// active, the feed turns the engine's visual profiler on until its last listener lets go; it tells no frame until
/// the marks came, or could not.
class MarkFeed {
public:
	/// The module's feed.
	static MarkFeed &shared();

	/// Whether there is a rendering device to read (none headless or with the Compatibility renderer).
	static bool has_device();

	/// Tells `listener` of each frame from now on; false, with nothing held, where there is no rendering device.
	bool hold(GpuFrameListener &listener);
	/// Lets `listener` go (nothing for one not held).
	void release(GpuFrameListener &listener);
	bool held() const { return !held_.empty(); }

	/// Lets every listener go and waits for the calls the render thread still has; the module calls it as the library
	/// unloads.
	void shut_down();

private:
	/// The frames the main thread may fall behind the render thread before one goes missing.
	static constexpr std::size_t FRAMES_BEHIND = 4;
	/// The frames drawn that the renderer's marks may take to come back once the profiler is on.
	static constexpr int SETTLING_FRAMES = 16;

	static void on_pre_draw();
	static void read_on_render_thread();
	void frame_drawn();
	/// Whether the renderer's marks are there or known not to come, from the frame just read.
	bool settle(const GpuFrame &frame);
	void start();
	void stop();

	logic::ListenerList<GpuFrameListener> listeners_;
	/// The listeners held; the list above may keep the empty place of one let go while it is told.
	std::vector<GpuFrameListener *> held_;
	/// Set on the main thread before the first call that reads it.
	godot::RenderingDevice *device_ = nullptr;
	GpuFrame frame_;
	bool settled_ = false;
	/// Whether the feed turned the visual profiler on, and the frames it still waits for its marks.
	bool profiling_ = false;
	int settling_ = 0;
	bool asked_ = false;

	FrameQueue<GpuFrame, FRAMES_BEHIND> queue_;
	/// The render thread's.
	GpuFrame reading_;
};

} // namespace gubbins::gpu_passes
