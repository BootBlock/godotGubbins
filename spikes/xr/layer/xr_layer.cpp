// The spike's OpenXR API layer: it times xrWaitFrame, xrBeginFrame, xrEndFrame and xrSyncActions exactly, and passes
// every call on unchanged. The loader finds it by its manifest (XR_API_LAYER_PATH) and loads it when it is asked for
// (XR_ENABLE_API_LAYERS). It asks for no extension and changes no structure.
//
// With GUBBINS_XR_LAYER_LOG set to a file, it writes the runtime's name and each call's count, mean and worst time
// there as the application destroys its instance.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <openxr/openxr.h>
#include <openxr/openxr_loader_negotiation.h>

#include "call_times.h"

#if defined(_WIN32)
#define GUBBINS_LAYER_EXPORT extern "C" __declspec(dllexport)
#else
#define GUBBINS_LAYER_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {

using gubbins::xr_layer::Call;
using gubbins::xr_layer::CallRing;
using gubbins::xr_layer::CallTimes;

constexpr const char *LAYER_NAME = "XR_APILAYER_GUBBINS_timing";

CallTimes call_times;

/// The next layer's calls, or the runtime's. An application has one instance at a time.
struct Next {
	PFN_xrGetInstanceProcAddr get_instance_proc_addr = nullptr;
	PFN_xrDestroyInstance destroy_instance = nullptr;
	PFN_xrGetInstanceProperties get_instance_properties = nullptr;
	PFN_xrWaitFrame wait_frame = nullptr;
	PFN_xrBeginFrame begin_frame = nullptr;
	PFN_xrEndFrame end_frame = nullptr;
	PFN_xrSyncActions sync_actions = nullptr;
};
Next next;

std::int64_t now_ns() {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
			.count();
}

/// Makes `function` and adds its time to `call`'s ring.
template <typename Function>
XrResult timed(Call call, Function function) {
	const std::int64_t start = now_ns();
	const XrResult result = function();
	call_times.ring(call).add(start, now_ns() - start);
	return result;
}

void write_log(XrInstance instance) {
	const char *path = std::getenv("GUBBINS_XR_LAYER_LOG");
	if (path == nullptr || *path == '\0') {
		return;
	}
	std::FILE *file = std::fopen(path, "w");
	if (file == nullptr) {
		return;
	}
	XrInstanceProperties properties{ XR_TYPE_INSTANCE_PROPERTIES, nullptr, 0, "" };
	if (next.get_instance_properties != nullptr && XR_SUCCEEDED(next.get_instance_properties(instance, &properties))) {
		std::fprintf(file, "runtime,%s,%u.%u.%u\n", properties.runtimeName,
				static_cast<unsigned>(XR_VERSION_MAJOR(properties.runtimeVersion)),
				static_cast<unsigned>(XR_VERSION_MINOR(properties.runtimeVersion)),
				static_cast<unsigned>(XR_VERSION_PATCH(properties.runtimeVersion)));
	}
	std::fprintf(file, "call,count,mean_us,worst_us\n");
	constexpr const char *NAMES[] = { "xrWaitFrame", "xrBeginFrame", "xrEndFrame", "xrSyncActions" };
	static_assert(std::size(NAMES) == gubbins::xr_layer::CALL_COUNT);
	for (std::size_t index = 0; index < call_times.rings.size(); ++index) {
		const CallRing &ring = call_times.rings[index];
		const std::uint64_t count = ring.count.load();
		const double mean = count > 0 ? static_cast<double>(ring.total_ns.load()) / static_cast<double>(count) : 0.0;
		std::fprintf(file, "%s,%llu,%.1f,%.1f\n", NAMES[index], static_cast<unsigned long long>(count), mean / 1e3,
				static_cast<double>(ring.worst_ns.load()) / 1e3);
	}
	std::fclose(file);
}

XRAPI_ATTR XrResult XRAPI_CALL layer_wait_frame(XrSession session, const XrFrameWaitInfo *info, XrFrameState *state) {
	return timed(Call::WAIT_FRAME, [&] { return next.wait_frame(session, info, state); });
}

XRAPI_ATTR XrResult XRAPI_CALL layer_begin_frame(XrSession session, const XrFrameBeginInfo *info) {
	return timed(Call::BEGIN_FRAME, [&] { return next.begin_frame(session, info); });
}

XRAPI_ATTR XrResult XRAPI_CALL layer_end_frame(XrSession session, const XrFrameEndInfo *info) {
	return timed(Call::END_FRAME, [&] { return next.end_frame(session, info); });
}

XRAPI_ATTR XrResult XRAPI_CALL layer_sync_actions(XrSession session, const XrActionsSyncInfo *info) {
	return timed(Call::SYNC_ACTIONS, [&] { return next.sync_actions(session, info); });
}

XRAPI_ATTR XrResult XRAPI_CALL layer_destroy_instance(XrInstance instance) {
	write_log(instance);
	const PFN_xrDestroyInstance destroy = next.destroy_instance;
	next = Next();
	return destroy(instance);
}

XRAPI_ATTR XrResult XRAPI_CALL layer_get_instance_proc_addr(XrInstance instance, const char *name,
		PFN_xrVoidFunction *function) {
	if (name == nullptr || function == nullptr) {
		return XR_ERROR_VALIDATION_FAILURE;
	}
	struct Hook {
		const char *name;
		PFN_xrVoidFunction function;
		bool available;
	};
	const Hook hooks[] = {
		{ "xrGetInstanceProcAddr", reinterpret_cast<PFN_xrVoidFunction>(&layer_get_instance_proc_addr), true },
		{ "xrDestroyInstance", reinterpret_cast<PFN_xrVoidFunction>(&layer_destroy_instance),
				next.destroy_instance != nullptr },
		{ "xrWaitFrame", reinterpret_cast<PFN_xrVoidFunction>(&layer_wait_frame), next.wait_frame != nullptr },
		{ "xrBeginFrame", reinterpret_cast<PFN_xrVoidFunction>(&layer_begin_frame), next.begin_frame != nullptr },
		{ "xrEndFrame", reinterpret_cast<PFN_xrVoidFunction>(&layer_end_frame), next.end_frame != nullptr },
		{ "xrSyncActions", reinterpret_cast<PFN_xrVoidFunction>(&layer_sync_actions), next.sync_actions != nullptr },
	};
	for (const Hook &hook : hooks) {
		if (hook.available && std::strcmp(name, hook.name) == 0) {
			*function = hook.function;
			return XR_SUCCESS;
		}
	}
	if (next.get_instance_proc_addr == nullptr) {
		*function = nullptr;
		return XR_ERROR_HANDLE_INVALID;
	}
	return next.get_instance_proc_addr(instance, name, function);
}

template <typename Function>
void find(XrInstance instance, const char *name, Function &function) {
	PFN_xrVoidFunction found = nullptr;
	function = XR_SUCCEEDED(next.get_instance_proc_addr(instance, name, &found)) ?
			reinterpret_cast<Function>(found) :
			nullptr;
}

XRAPI_ATTR XrResult XRAPI_CALL layer_create_instance(const XrInstanceCreateInfo *info,
		const XrApiLayerCreateInfo *layer_info, XrInstance *instance) {
	if (layer_info == nullptr || layer_info->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_CREATE_INFO ||
			layer_info->nextInfo == nullptr ||
			layer_info->nextInfo->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_NEXT_INFO ||
			std::strcmp(layer_info->nextInfo->layerName, LAYER_NAME) != 0) {
		return XR_ERROR_INITIALIZATION_FAILED;
	}
	XrApiLayerCreateInfo rest = *layer_info;
	rest.nextInfo = layer_info->nextInfo->next;
	const XrResult result = layer_info->nextInfo->nextCreateApiLayerInstance(info, &rest, instance);
	if (XR_FAILED(result)) {
		return result;
	}
	next.get_instance_proc_addr = layer_info->nextInfo->nextGetInstanceProcAddr;
	find(*instance, "xrDestroyInstance", next.destroy_instance);
	find(*instance, "xrGetInstanceProperties", next.get_instance_properties);
	find(*instance, "xrWaitFrame", next.wait_frame);
	find(*instance, "xrBeginFrame", next.begin_frame);
	find(*instance, "xrEndFrame", next.end_frame);
	find(*instance, "xrSyncActions", next.sync_actions);
	return result;
}

} // namespace

/// The times, for a reader in the same process that finds this library loaded.
GUBBINS_LAYER_EXPORT const CallTimes *gubbins_xr_layer_times() {
	return &call_times;
}

GUBBINS_LAYER_EXPORT XRAPI_ATTR XrResult XRAPI_CALL xrNegotiateLoaderApiLayerInterface(
		const XrNegotiateLoaderInfo *loader, const char *layer_name, XrNegotiateApiLayerRequest *request) {
	if (loader == nullptr || request == nullptr || loader->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO ||
			loader->structVersion != XR_LOADER_INFO_STRUCT_VERSION ||
			loader->structSize != sizeof(XrNegotiateLoaderInfo) ||
			request->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST ||
			request->structVersion != XR_API_LAYER_INFO_STRUCT_VERSION ||
			request->structSize != sizeof(XrNegotiateApiLayerRequest) ||
			loader->minInterfaceVersion > XR_CURRENT_LOADER_API_LAYER_VERSION ||
			loader->maxInterfaceVersion < XR_CURRENT_LOADER_API_LAYER_VERSION ||
			(layer_name != nullptr && std::strcmp(layer_name, LAYER_NAME) != 0)) {
		return XR_ERROR_INITIALIZATION_FAILED;
	}
	request->layerInterfaceVersion = XR_CURRENT_LOADER_API_LAYER_VERSION;
	// The engine asks for 1.1 first, then 1.0; the calls timed here are the same in both.
	request->layerApiVersion = loader->maxApiVersion < XR_CURRENT_API_VERSION ? loader->maxApiVersion :
																				 XR_CURRENT_API_VERSION;
	request->getInstanceProcAddr = &layer_get_instance_proc_addr;
	request->createApiLayerInstance = &layer_create_instance;
	return XR_SUCCESS;
}
