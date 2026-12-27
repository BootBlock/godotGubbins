#include "core/gpu_pass_track.h"

namespace gubbins {

namespace {

GpuPassTrack *registered = nullptr;

} // namespace

void set_gpu_pass_track(GpuPassTrack *track) {
	registered = track;
}

GpuPassTrack *gpu_pass_track() {
	return registered;
}

} // namespace gubbins
