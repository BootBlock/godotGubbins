#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace gubbins {

/// One run of a pass on the GPU, in nanoseconds of the GPU's clock from the first mark of its frame.
struct GpuPassSpan {
	/// The pass, as `GpuPassTrack::names` lists it.
	std::uint32_t name = 0;
	std::uint64_t start_nsec = 0;
	std::uint64_t end_nsec = 0;
};

/// Told of each frame's runs, on the main thread and some frames after it was drawn.
class GpuPassListener {
public:
	virtual ~GpuPassListener() = default;
	/// The frame that the render thread began to draw at `written_usec` (`Time.get_ticks_usec`). The spans are the
	/// call's alone.
	virtual void gpu_passes(std::int64_t written_usec, std::span<const GpuPassSpan> spans) = 0;
};

/// The passes of each frame as a capture reads them, which the gpu_passes module registers while it runs
/// (`set_gpu_pass_track`), so Capture draws them without depending on that module.
class GpuPassTrack {
public:
	virtual ~GpuPassTrack() = default;

	/// Tells `listener` of each frame from now on: false, with nothing held, where there is no rendering device.
	virtual bool hold(GpuPassListener &listener) = 0;
	/// Lets `listener` go (nothing for one not held).
	virtual void release(GpuPassListener &listener) = 0;
	/// The path of every pass, by the number its spans have. The numbers stand until the last listener lets go.
	virtual std::vector<std::string> names() const = 0;

protected:
	GpuPassTrack() = default;
	GpuPassTrack(const GpuPassTrack &) = default;
	GpuPassTrack &operator=(const GpuPassTrack &) = default;
};

/// Registers the track (null while the module does not run).
void set_gpu_pass_track(GpuPassTrack *track);
/// The track, or null.
GpuPassTrack *gpu_pass_track();

} // namespace gubbins
