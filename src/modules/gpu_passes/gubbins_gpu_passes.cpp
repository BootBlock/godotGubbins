#include "modules/gpu_passes/gubbins_gpu_passes.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "modules/gpu_passes/mark_feed.h"

namespace gubbins {

void GubbinsGpuPasses::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsGpuPasses", D_METHOD("record", "frames", "warm_up"), &GubbinsGpuPasses::record,
			DEFVAL(DEFAULT_FRAMES), DEFVAL(DEFAULT_WARM_UP));
	ClassDB::bind_static_method("GubbinsGpuPasses", D_METHOD("is_reading"), &GubbinsGpuPasses::is_reading);
}

godot::Ref<GubbinsGpuPassRun> GubbinsGpuPasses::record(int64_t frames, int64_t warm_up) {
	ERR_FAIL_COND_V_MSG(frames < 1, godot::Ref<GubbinsGpuPassRun>(), "GubbinsGpuPasses: a run has at least one frame.");
	godot::Ref<GubbinsGpuPassRun> run;
	run.instantiate();
	run->record(frames, warm_up);
	return run;
}

bool GubbinsGpuPasses::is_reading() {
	return gpu_passes::MarkFeed::shared().held();
}

} // namespace gubbins
