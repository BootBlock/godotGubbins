// The spike's SteamVR reader: a process of its own that joins SteamVR as a background application and prints the
// compositor's frame timing once a second, beside an OpenXR game that runs on SteamVR. A background application never
// starts SteamVR: where it does not run, the probe says so and ends with 2.
//
// openvr_probe [seconds]   (10 by default)
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include <openvr.h>

int main(int argc, char **argv) {
	const int seconds = argc > 1 ? std::atoi(argv[1]) : 10;
	vr::EVRInitError error = vr::VRInitError_None;
	vr::VR_Init(&error, vr::VRApplication_Background);
	if (error != vr::VRInitError_None) {
		std::printf("not available: %s\n", vr::VR_GetVRInitErrorAsSymbol(error));
		return 2;
	}
	vr::IVRCompositor *compositor = vr::VRCompositor();
	if (compositor == nullptr) {
		std::printf("not available: no compositor\n");
		vr::VR_Shutdown();
		return 2;
	}
	std::printf("frame,presents,mispresented,dropped,flags,app_gpu_ms,compositor_gpu_ms,total_gpu_ms,interval_ms\n");
	std::uint32_t last = 0;
	int read = 0;
	for (int second = 0; second < seconds; ++second) {
		std::this_thread::sleep_for(std::chrono::seconds(1));
		vr::Compositor_FrameTiming timing{};
		timing.m_nSize = sizeof(timing);
		if (!compositor->GetFrameTiming(&timing, 0) || timing.m_nFrameIndex == last) {
			std::printf("no new frame\n");
			continue;
		}
		last = timing.m_nFrameIndex;
		++read;
		std::printf("%u,%u,%u,%u,0x%x,%.2f,%.2f,%.2f,%.2f\n", timing.m_nFrameIndex, timing.m_nNumFramePresents,
				timing.m_nNumMisPresented, timing.m_nNumDroppedFrames, timing.m_nReprojectionFlags,
				timing.m_flPreSubmitGpuMs + timing.m_flPostSubmitGpuMs, timing.m_flCompositorRenderGpuMs,
				timing.m_flTotalRenderGpuMs, timing.m_flClientFrameIntervalMs);
	}
	vr::VR_Shutdown();
	return read > 0 ? 0 : 1;
}
