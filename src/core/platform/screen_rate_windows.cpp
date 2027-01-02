#include "core/platform/screen_rate.h"

#include <atomic>
#include <cwchar>
#include <vector>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/time.hpp>

#include "core/logic/kept_screen_rate.h"
#include "core/logic/worker_reading.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace gubbins::screen_rate {

namespace {

/// The screens that are on, with their rates.
struct Paths {
	std::vector<DISPLAYCONFIG_PATH_INFO> paths;
	std::vector<DISPLAYCONFIG_MODE_INFO> modes;

	void read() {
		UINT32 path_count = 0;
		UINT32 mode_count = 0;
		if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS) {
			paths.clear();
			return;
		}
		paths.resize(path_count);
		modes.resize(mode_count);
		const bool is_read = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(), &mode_count, modes.data(), nullptr) == ERROR_SUCCESS;
		paths.resize(is_read ? path_count : 0);
	}
};

bool is_named(const DISPLAYCONFIG_PATH_INFO &path, const wchar_t *device) {
	DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
	name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
	name.header.size = sizeof(name);
	name.header.adapterId = path.sourceInfo.adapterId;
	name.header.id = path.sourceInfo.id;
	return DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS && std::wcscmp(name.viewGdiDeviceName, device) == 0;
}

/// The rate of the screen with `window`, as `DisplayServer.screen_get_refresh_rate` finds it. That method holds the lock that
/// every other call of the display server needs, so the main thread would wait for a worker in it.
double hz_of(HWND window) {
	MONITORINFOEXW monitor{};
	monitor.cbSize = sizeof(monitor);
	if (window == nullptr || GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor) == FALSE) {
		return 0.0;
	}
	// Keeps its room from one reading to the next.
	thread_local Paths active;
	active.read();
	for (const DISPLAYCONFIG_PATH_INFO &path : active.paths) {
		const DISPLAYCONFIG_RATIONAL &rate = path.targetInfo.refreshRate;
		if (rate.Numerator != 0 && rate.Denominator != 0 && is_named(path, monitor.szDevice)) {
			return static_cast<double>(rate.Numerator) / static_cast<double>(rate.Denominator);
		}
	}
	DEVMODEW mode{};
	mode.dmSize = sizeof(mode);
	return EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) == FALSE ? 0.0 : static_cast<double>(mode.dmDisplayFrequency);
}

/// Reads the rate on a worker thread. The main thread tells it the window, because only the engine knows that.
class WindowReader {
public:
	void ask(std::int64_t now_usec) {
		if (!worker_.in_flight()) {
			find_window();
			worker_.ask(now_usec);
		}
	}
	bool claim() { return worker_.claim(); }
	const logic::TimedRate &in_force() const { return worker_.in_force(); }
	logic::TimedRate read() {
		find_window();
		logic::TimedRate rate;
		read_into(rate);
		return rate;
	}
	void stop() { worker_.stop(); }

private:
	static void find_window() {
		const std::int64_t handle = godot::DisplayServer::get_singleton()->window_get_native_handle(godot::DisplayServer::WINDOW_HANDLE);
		window_.store(reinterpret_cast<HWND>(static_cast<std::intptr_t>(handle)));
	}
	static void read_into(logic::TimedRate &rate) {
		rate.began_usec = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
		rate.hz = hz_of(window_.load());
	}

	inline static std::atomic<HWND> window_{ nullptr };
	logic::WorkerReading<logic::TimedRate, void (*)(logic::TimedRate &)> worker_{ 0, &read_into };
};

logic::KeptScreenRate<WindowReader> &rate() {
	static logic::KeptScreenRate<WindowReader> instance;
	return instance;
}

} // namespace

double hz(std::int64_t now_usec) {
	return rate().hz(now_usec);
}

bool is_known_since(std::int64_t usec, std::int64_t now_usec) {
	return rate().is_known_since(usec, now_usec);
}

void shut_down() {
	rate().stop();
}

} // namespace gubbins::screen_rate
