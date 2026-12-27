// Drives the API layer as the loader does, over a scripted next layer in place of a runtime: no loader, no runtime and
// no headset. The faults it catches: a negotiation the loader would refuse, or one accepted for another layer's name; the
// chain not moved on to the next layer; a call lost, its arguments or its result changed; a time not recorded, given to
// the wrong call, or shorter than the call; a call the layer does not time not passed on; and an instance that fails to
// start leaving the layer in the chain.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <chrono>
#include <cstring>
#include <thread>

#include <openxr/openxr.h>
#include <openxr/openxr_loader_negotiation.h>

#include "call_times.h"

extern "C" const gubbins::xr_layer::CallTimes *gubbins_xr_layer_times();
// The SDK declares it only where XR_EXTENSION_PROTOTYPES is set.
extern "C" XRAPI_ATTR XrResult XRAPI_CALL xrNegotiateLoaderApiLayerInterface(
		const XrNegotiateLoaderInfo *loader, const char *layer_name, XrNegotiateApiLayerRequest *request);

using gubbins::xr_layer::Call;
using gubbins::xr_layer::CallRing;

namespace {

constexpr const char *LAYER = "XR_APILAYER_GUBBINS_timing";
const auto INSTANCE = reinterpret_cast<XrInstance>(static_cast<std::uintptr_t>(0x11));
const auto SESSION = reinterpret_cast<XrSession>(static_cast<std::uintptr_t>(0x22));

struct Scripted {
	int waits = 0;
	int begins = 0;
	int ends = 0;
	int syncs = 0;
	int destroyed = 0;
	const void *last_info = nullptr;
	const XrApiLayerNextInfo *next_seen = nullptr;
	XrResult create_result = XR_SUCCESS;
};
Scripted scripted;

XRAPI_ATTR XrResult XRAPI_CALL next_wait(XrSession session, const XrFrameWaitInfo *info, XrFrameState *state) {
	CHECK(session == SESSION);
	++scripted.waits;
	scripted.last_info = info;
	std::this_thread::sleep_for(std::chrono::milliseconds(3));
	state->predictedDisplayTime = 1234;
	return XR_SESSION_LOSS_PENDING; // a success code other than XR_SUCCESS, which must come back unchanged
}
XRAPI_ATTR XrResult XRAPI_CALL next_begin(XrSession, const XrFrameBeginInfo *) {
	++scripted.begins;
	return XR_FRAME_DISCARDED;
}
XRAPI_ATTR XrResult XRAPI_CALL next_end(XrSession, const XrFrameEndInfo *info) {
	++scripted.ends;
	scripted.last_info = info;
	return XR_ERROR_SESSION_NOT_RUNNING;
}
XRAPI_ATTR XrResult XRAPI_CALL next_sync(XrSession, const XrActionsSyncInfo *) {
	++scripted.syncs;
	return XR_SESSION_NOT_FOCUSED;
}
XRAPI_ATTR XrResult XRAPI_CALL next_destroy(XrInstance instance) {
	CHECK(instance == INSTANCE);
	++scripted.destroyed;
	return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL next_poll(XrInstance, XrEventDataBuffer *) {
	return XR_EVENT_UNAVAILABLE;
}

XRAPI_ATTR XrResult XRAPI_CALL next_proc(XrInstance, const char *name, PFN_xrVoidFunction *function) {
	const struct {
		const char *name;
		PFN_xrVoidFunction function;
	} known[] = {
		{ "xrWaitFrame", reinterpret_cast<PFN_xrVoidFunction>(&next_wait) },
		{ "xrBeginFrame", reinterpret_cast<PFN_xrVoidFunction>(&next_begin) },
		{ "xrEndFrame", reinterpret_cast<PFN_xrVoidFunction>(&next_end) },
		{ "xrSyncActions", reinterpret_cast<PFN_xrVoidFunction>(&next_sync) },
		{ "xrDestroyInstance", reinterpret_cast<PFN_xrVoidFunction>(&next_destroy) },
		{ "xrPollEvent", reinterpret_cast<PFN_xrVoidFunction>(&next_poll) },
	};
	for (const auto &entry : known) {
		if (std::strcmp(entry.name, name) == 0) {
			*function = entry.function;
			return XR_SUCCESS;
		}
	}
	*function = nullptr;
	return XR_ERROR_FUNCTION_UNSUPPORTED;
}

XRAPI_ATTR XrResult XRAPI_CALL next_create(const XrInstanceCreateInfo *, const XrApiLayerCreateInfo *info,
		XrInstance *instance) {
	scripted.next_seen = info->nextInfo;
	*instance = INSTANCE;
	return scripted.create_result;
}

/// Asks the layer for its calls with the loader's own values (loader 1.1.65).
XrResult negotiate(XrNegotiateApiLayerRequest &request, const char *name = LAYER, std::uint32_t oldest = 1) {
	XrNegotiateLoaderInfo loader{};
	loader.structType = XR_LOADER_INTERFACE_STRUCT_LOADER_INFO;
	loader.structVersion = XR_LOADER_INFO_STRUCT_VERSION;
	loader.structSize = sizeof(loader);
	loader.minInterfaceVersion = oldest;
	loader.maxInterfaceVersion = oldest > XR_CURRENT_LOADER_API_LAYER_VERSION ? oldest :
																				XR_CURRENT_LOADER_API_LAYER_VERSION;
	loader.minApiVersion = XR_MAKE_VERSION(1, 0, 0);
	loader.maxApiVersion = XR_MAKE_VERSION(1, 0x3ff, 0xfff);
	request = {};
	request.structType = XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST;
	request.structVersion = XR_API_LAYER_INFO_STRUCT_VERSION;
	request.structSize = sizeof(request);
	return xrNegotiateLoaderApiLayerInterface(&loader, name, &request);
}

/// Creates the instance through the layer, whose next layer is the scripted one and has one more below it.
XrResult create(const XrNegotiateApiLayerRequest &request, XrInstance &instance, XrApiLayerNextInfo &below) {
	static XrApiLayerNextInfo own;
	below = {};
	own = {};
	own.structType = XR_LOADER_INTERFACE_STRUCT_API_LAYER_NEXT_INFO;
	own.structVersion = XR_API_LAYER_NEXT_INFO_STRUCT_VERSION;
	own.structSize = sizeof(own);
	std::memcpy(own.layerName, LAYER, std::strlen(LAYER) + 1);
	own.nextGetInstanceProcAddr = &next_proc;
	own.nextCreateApiLayerInstance = &next_create;
	own.next = &below;
	XrApiLayerCreateInfo layer_info{};
	layer_info.structType = XR_LOADER_INTERFACE_STRUCT_API_LAYER_CREATE_INFO;
	layer_info.structVersion = XR_API_LAYER_CREATE_INFO_STRUCT_VERSION;
	layer_info.structSize = sizeof(layer_info);
	layer_info.nextInfo = &own;
	XrInstanceCreateInfo info{};
	info.type = XR_TYPE_INSTANCE_CREATE_INFO;
	return request.createApiLayerInstance(&info, &layer_info, &instance);
}

template <typename Function>
Function proc(const XrNegotiateApiLayerRequest &request, const char *name) {
	PFN_xrVoidFunction found = nullptr;
	REQUIRE(request.getInstanceProcAddr(INSTANCE, name, &found) == XR_SUCCESS);
	return reinterpret_cast<Function>(found);
}

const CallRing &ring(Call call) {
	return gubbins_xr_layer_times()->rings[static_cast<std::size_t>(call)];
}

} // namespace

TEST_CASE("the layer negotiates with the loader, and only for its own name and version") {
	XrNegotiateApiLayerRequest request{};
	CHECK(negotiate(request) == XR_SUCCESS);
	CHECK(request.layerInterfaceVersion == 1);
	CHECK(request.getInstanceProcAddr != nullptr);
	CHECK(request.createApiLayerInstance != nullptr);
	CHECK(negotiate(request, "XR_APILAYER_OTHER") == XR_ERROR_INITIALIZATION_FAILED);
	CHECK(negotiate(request, LAYER, 2) == XR_ERROR_INITIALIZATION_FAILED);
}

TEST_CASE("an instance that does not start leaves nothing behind") {
	XrNegotiateApiLayerRequest request{};
	REQUIRE(negotiate(request) == XR_SUCCESS);
	scripted = {};
	scripted.create_result = XR_ERROR_API_VERSION_UNSUPPORTED; // what the engine's first try gets from a 1.0 runtime
	XrInstance instance = XR_NULL_HANDLE;
	XrApiLayerNextInfo below;
	CHECK(create(request, instance, below) == XR_ERROR_API_VERSION_UNSUPPORTED);
	PFN_xrVoidFunction found = nullptr;
	CHECK(XR_FAILED(request.getInstanceProcAddr(XR_NULL_HANDLE, "xrWaitFrame", &found)));
	CHECK(found == nullptr);
}

TEST_CASE("each call is passed on unchanged and timed under its own name") {
	XrNegotiateApiLayerRequest request{};
	REQUIRE(negotiate(request) == XR_SUCCESS);
	scripted = {};
	XrInstance instance = XR_NULL_HANDLE;
	XrApiLayerNextInfo below;
	REQUIRE(create(request, instance, below) == XR_SUCCESS);
	CHECK(instance == INSTANCE);
	CHECK(scripted.next_seen == &below); // the next layer sees the one below it, not itself

	const XrFrameWaitInfo wait_info{ XR_TYPE_FRAME_WAIT_INFO, nullptr };
	XrFrameState state{ XR_TYPE_FRAME_STATE, nullptr, 0, 0, XR_FALSE };
	const auto wait = proc<PFN_xrWaitFrame>(request, "xrWaitFrame");
	CHECK(wait(SESSION, &wait_info, &state) == XR_SESSION_LOSS_PENDING);
	CHECK(state.predictedDisplayTime == 1234);
	CHECK(scripted.last_info == &wait_info);
	CHECK(wait(SESSION, &wait_info, &state) == XR_SESSION_LOSS_PENDING);
	CHECK(scripted.waits == 2);
	CHECK(ring(Call::WAIT_FRAME).count == 2);
	CHECK(ring(Call::WAIT_FRAME).times[1].length_ns >= 2'500'000); // the scripted wait sleeps for 3 ms
	CHECK(ring(Call::WAIT_FRAME).times[1].start_ns > ring(Call::WAIT_FRAME).times[0].start_ns);
	CHECK(ring(Call::WAIT_FRAME).worst_ns >= ring(Call::WAIT_FRAME).times[1].length_ns);

	const XrFrameBeginInfo begin_info{ XR_TYPE_FRAME_BEGIN_INFO, nullptr };
	CHECK(proc<PFN_xrBeginFrame>(request, "xrBeginFrame")(SESSION, &begin_info) == XR_FRAME_DISCARDED);
	const XrFrameEndInfo end_info{ XR_TYPE_FRAME_END_INFO, nullptr, 0, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, 0, nullptr };
	CHECK(proc<PFN_xrEndFrame>(request, "xrEndFrame")(SESSION, &end_info) == XR_ERROR_SESSION_NOT_RUNNING);
	CHECK(scripted.last_info == &end_info);
	const XrActionsSyncInfo sync_info{ XR_TYPE_ACTIONS_SYNC_INFO, nullptr, 0, nullptr };
	CHECK(proc<PFN_xrSyncActions>(request, "xrSyncActions")(SESSION, &sync_info) == XR_SESSION_NOT_FOCUSED);
	CHECK(scripted.begins == 1);
	CHECK(scripted.ends == 1);
	CHECK(scripted.syncs == 1);
	CHECK(ring(Call::BEGIN_FRAME).count == 1);
	CHECK(ring(Call::END_FRAME).count == 1);
	CHECK(ring(Call::SYNC_ACTIONS).count == 1);

	CHECK(proc<PFN_xrPollEvent>(request, "xrPollEvent") == &next_poll); // not timed: the next layer's own
	PFN_xrVoidFunction found = nullptr;
	CHECK(request.getInstanceProcAddr(INSTANCE, "xrNoSuchCall", &found) == XR_ERROR_FUNCTION_UNSUPPORTED);

	CHECK(proc<PFN_xrDestroyInstance>(request, "xrDestroyInstance")(INSTANCE) == XR_SUCCESS);
	CHECK(scripted.destroyed == 1);
}
