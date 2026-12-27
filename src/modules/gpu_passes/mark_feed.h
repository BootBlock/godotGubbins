#pragma once

#include <atomic>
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
	/// The feed's own number of it: one more for each frame drawn, so a gap is a frame whose marks were lost. The
	/// engine's number does not serve: it is the main thread's count, which the render thread may meet twice or miss.
	std::uint64_t number = 0;
	/// When the render thread began to draw it (`Time.get_ticks_usec`), and the GPU's clock at its first mark, which a
	/// game may write before that.
	std::int64_t written_usec = 0;
	std::uint64_t start_nsec = 0;
	/// Whether it is a measure of the game: not where it was drawn while a headset is not in use.
	bool measured = true;
	std::vector<godot::String> names;
	std::vector<std::uint64_t> gpu_nsec;
};

/// Told of each frame's timestamps, on the main thread.
class GpuFrameListener {
public:
	virtual ~GpuFrameListener() = default;
	virtual void gpu_frame(const GpuFrame &frame) = 0;
	/// Told once the marks of `MarkFeed::LOST_IN_A_ROW` frames in a row were lost, and again after as many more.
	virtual void gpu_frames_lost() = 0;
};

/// Reads one frame's marks after another into a table of its own, which knows a name again by its place in the frame
/// before, so a frame like the last one turns no name into text.
class MarkReader {
public:
	explicit MarkReader(PassGrammar grammar = {}) : table_(std::move(grammar)) {}

	void read(const GpuFrame &frame);
	const PassTable &table() const { return table_; }
	/// Keeps each run of each pass in the table too (`PassTable::spans`).
	void keep_spans() { table_.keep_spans(); }

private:
	PassTable table_;
	std::vector<godot::String> names_;
	std::vector<Mark> marks_;
};

/// The one reader of the main rendering device's timestamps. While a listener is held it asks the render thread for
/// them once a frame drawn, as the frame begins, and tells its listeners on the main thread; with none it is connected
/// to nothing and asks for nothing. Every call is the main thread's.
///
/// It writes a mark of its own as each frame begins, new for each time the feed starts, and takes it out again before it
/// tells the frame. A frame without it was drawn before the feed started, or lost its marks to a read back from the GPU
/// (the engine starts the frame's marks again there): neither is told, and the second leaves a gap in the numbers.
/// A frame drawn while a headset is not in use gets a second mark, so what is read back later still says so
/// (`GpuFrame::measured`).
///
/// The renderer marks its own passes only while the engine profiles the GPU. Where it does not, and a debugger is
/// active, the feed turns the engine's visual profiler on until its last listener lets go; it tells no frame until
/// the marks came, or could not.
class MarkFeed {
public:
	/// The frames in a row that lose their marks before its listeners hear of it.
	static constexpr int LOST_IN_A_ROW = 120;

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
	/// The frames of its own that may come back without the renderer's marks after the profiler was turned on.
	static constexpr int SETTLING_FRAMES = 16;

	static void on_pre_draw();
	/// The render thread's, for a frame that is a measure of the game and for one that is not: a function each, so that
	/// the state goes with the call and binds nothing.
	static void read_on_render_thread();
	static void read_unused_on_render_thread();
	void frame_drawn();
	/// Takes the feed's own marks out of `frame` and sets whether it is measured; false where it has none.
	bool take_own_mark(GpuFrame &frame) const;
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
	int lost_ = 0;
	/// Whether the feed turned the visual profiler on.
	bool profiling_ = false;
	/// Whether it waits for the profiler's marks, and for how many frames more.
	bool waiting_ = false;
	int settling_ = 0;
	/// The feed's own mark since it last started.
	godot::String own_mark_;
	bool asked_ = false;

	/// The times the feed has started, which names its own mark.
	std::atomic<std::uint64_t> starts_ = 0;
	FrameQueue<GpuFrame, FRAMES_BEHIND> queue_;
	/// The render thread's: the frame it fills, the frames it has read, and the mark it writes.
	GpuFrame reading_;
	std::uint64_t reads_ = 0;
	std::uint64_t marked_start_ = 0;
	godot::String written_mark_;
};

} // namespace gubbins::gpu_passes
