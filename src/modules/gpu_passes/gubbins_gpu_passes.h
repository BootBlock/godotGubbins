#pragma once

#include <cstdint>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>

#include "modules/gpu_passes/gubbins_gpu_pass_run.h"

namespace gubbins {

/// The GPU time of each pass (the gpu_passes module), read from the timestamps of the game's rendering device: those
/// the game writes in pairs (`RenderingDevice.capture_timestamp`), and the renderer's own while the engine profiles the
/// GPU. Nothing is read, and the render thread is asked for nothing, while no run records.
class GubbinsGpuPasses : public godot::Object {
	GDCLASS(GubbinsGpuPasses, godot::Object)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t DEFAULT_FRAMES = 600;
	static constexpr int64_t DEFAULT_WARM_UP = 120;

	/// Starts a run of `frames` frames after a warm-up of `warm_up`. It always emits `finished(result)`, on a later
	/// frame, and where nothing can be measured the result says why. `await GubbinsGpuPasses.record().finished` needs no
	/// other hold on the run. Null, with an error, for a length no run may
	/// have (`GubbinsGpuPassRun::MAX_FRAMES`).
	static godot::Ref<GubbinsGpuPassRun> record(int64_t frames, int64_t warm_up);
	/// Whether the game's timestamps are read now.
	static bool is_reading();
};

} // namespace gubbins
