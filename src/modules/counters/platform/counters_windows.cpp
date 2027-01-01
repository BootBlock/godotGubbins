// The Windows reader of the counters: the process's times and memory from the kernel, the machine's processor use
// and each graphics engine's load from the Performance Data Helper (pdh.dll), and the video memory from DXGI
// (dxgi.dll). Both libraries are loaded at the first read that needs one, from the system folder only, so a missing
// one is a reason a counter has no value, never a library that fails to load.
#include "modules/counters/platform/counters_platform.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>

#include <d3dkmthk.h>
#include <dxgi1_4.h>
#include <malloc.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <wrl/client.h>

#include "modules/counters/logic/cpu_share.h"
#include "modules/counters/logic/gpu_engines.h"
#include "modules/counters/logic/only_match.h"

namespace gubbins::counters {

namespace {

using Microsoft::WRL::ComPtr;

/// The counters' English paths: language-neutral, so a localised Windows finds them too.
constexpr const wchar_t *MACHINE_CPU_PATH = L"\\Processor Information(_Total)\\% Processor Utility";
constexpr const wchar_t *GPU_ENGINE_PATH = L"\\GPU Engine(*)\\Utilization Percentage";

/// Windows' time counters' units a second (100 ns).
constexpr std::int64_t TICKS_PER_SECOND = 10'000'000;

/// The calls of the engines' array with a buffer in one read: the instances can grow between the call that sizes the
/// buffer and the next, so a third covers that.
constexpr int ARRAY_ATTEMPTS = 3;

/// What opening something gave: nothing tried yet, open, or why it could not be.
struct Outcome {
	bool tried = false;
	CounterReason reason = CounterReason::AVAILABLE;
	std::int64_t status = 0;

	bool failed() const { return tried && reason != CounterReason::AVAILABLE; }
	void fail(CounterReason why, std::int64_t code) {
		tried = true;
		reason = why;
		status = code;
	}
	void succeed() {
		tried = true;
		reason = CounterReason::AVAILABLE;
		status = 0;
	}
};

std::int64_t ticks_of(const FILETIME &time) {
	return static_cast<std::int64_t>((static_cast<std::uint64_t>(time.dwHighDateTime) << 32U) | time.dwLowDateTime);
}

std::int64_t last_error() {
	return static_cast<std::int64_t>(GetLastError());
}

/// The wall clock in Windows' time units, for the span a process's processor time is shared over.
std::int64_t wall_ticks() {
	using Ticks = std::chrono::duration<std::int64_t, std::ratio<1, TICKS_PER_SECOND>>;
	return std::chrono::duration_cast<Ticks>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// The process's memory counters, or false (with the error kept) where Windows gives none.
bool process_memory(PROCESS_MEMORY_COUNTERS_EX &counters) {
	counters = PROCESS_MEMORY_COUNTERS_EX{};
	counters.cb = sizeof(counters);
	return K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters),
				   sizeof(counters)) != FALSE;
}

/// The bytes allocated in `heap`, or below zero where `summary` (kernel32's HeapSummary) gives none.
std::int64_t allocated_bytes(decltype(&HeapSummary) summary, HANDLE heap) {
	HEAP_SUMMARY figures{};
	figures.cb = sizeof(figures);
	return heap != nullptr && summary(heap, 0, &figures) != FALSE ? static_cast<std::int64_t>(figures.cbAllocated) : -1;
}

/// The heap of the C runtime msvcrt.dll, which the engine's own builds use, kept loaded while this lives.
class SystemRuntimeHeap {
public:
	SystemRuntimeHeap() {
		if (GetModuleHandleExW(0, L"msvcrt.dll", &module_) == FALSE) {
			module_ = nullptr;
			return;
		}
		const FARPROC found = GetProcAddress(module_, "_get_heap_handle");
		if (found != nullptr) {
			const auto heap_handle = reinterpret_cast<std::intptr_t(__cdecl *)()>(reinterpret_cast<void *>(found));
			heap_ = reinterpret_cast<HANDLE>(heap_handle());
		}
	}
	~SystemRuntimeHeap() {
		if (module_ != nullptr) {
			FreeLibrary(module_);
		}
	}
	SystemRuntimeHeap(const SystemRuntimeHeap &) = delete;
	SystemRuntimeHeap &operator=(const SystemRuntimeHeap &) = delete;

	bool is_loaded() const { return module_ != nullptr; }
	/// Null where the runtime does not name its heap.
	HANDLE heap() const { return heap_; }

private:
	HMODULE module_ = nullptr;
	HANDLE heap_ = nullptr;
};

/// A system library, loaded from the system folder only, and freed as it goes.
class SystemLibrary {
public:
	SystemLibrary() = default;
	~SystemLibrary() { free(); }
	SystemLibrary(const SystemLibrary &) = delete;
	SystemLibrary &operator=(const SystemLibrary &) = delete;

	/// Loads `name` at the first call; false (with why in `outcome`) where it did not load.
	bool load(const wchar_t *name) {
		if (!outcome.tried) {
			module_ = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (module_ == nullptr) {
				outcome.fail(CounterReason::LIBRARY_MISSING, last_error());
			} else {
				outcome.succeed();
			}
		}
		return !outcome.failed();
	}

	/// The function `name` as a `Function`, or null (the outcome then the interface missing).
	template <typename Function>
	Function function(const char *name) {
		FARPROC found = module_ != nullptr ? GetProcAddress(module_, name) : nullptr;
		if (found == nullptr) {
			outcome.fail(CounterReason::INTERFACE_MISSING, last_error());
			return nullptr;
		}
		return reinterpret_cast<Function>(reinterpret_cast<void *>(found));
	}

	void free() {
		if (module_ != nullptr) {
			FreeLibrary(module_);
			module_ = nullptr;
		}
		outcome = Outcome{};
	}

	Outcome outcome;

private:
	HMODULE module_ = nullptr;
};

/// The Performance Data Helper's query of the machine's processor use and the graphics engines' load: a counter is in
/// the query only while it is read (the engines' wildcard costs a walk of every instance each collection).
class PdhQuery {
public:
	~PdhQuery() { close(); }

	/// Opens the library and the query at the first call; false (with why in `outcome()`) where it could not, and
	/// never tried again until the query closes.
	bool open() {
		if (query_ != nullptr) {
			return true;
		}
		if (library_.outcome.failed() || !library_.load(L"pdh.dll")) {
			return false;
		}
		open_query_ = library_.function<decltype(&PdhOpenQueryW)>("PdhOpenQueryW");
		add_counter_ = library_.function<decltype(&PdhAddEnglishCounterW)>("PdhAddEnglishCounterW");
		remove_counter_ = library_.function<decltype(&PdhRemoveCounter)>("PdhRemoveCounter");
		collect_ = library_.function<decltype(&PdhCollectQueryData)>("PdhCollectQueryData");
		value_ = library_.function<decltype(&PdhGetFormattedCounterValue)>("PdhGetFormattedCounterValue");
		array_ = library_.function<decltype(&PdhGetFormattedCounterArrayW)>("PdhGetFormattedCounterArrayW");
		close_query_ = library_.function<decltype(&PdhCloseQuery)>("PdhCloseQuery");
		if (library_.outcome.failed()) {
			return false;
		}
		const PDH_STATUS status = open_query_(nullptr, 0, &query_);
		if (status != ERROR_SUCCESS) {
			query_ = nullptr;
			library_.outcome.fail(CounterReason::CALL_FAILED, static_cast<std::int64_t>(status));
			return false;
		}
		return true;
	}

	const Outcome &outcome() const { return library_.outcome; }

	/// A counter of the query by its English path: in the query while `wanted`, out of it otherwise. Its outcome
	/// keeps why it could not be added, never tried again until the query closes.
	struct Counter {
		const wchar_t *path;
		PDH_HCOUNTER handle = nullptr;
		Outcome outcome;
	};

	/// Puts `counter` in the query where `wanted` and takes it out where not; true while it is in.
	bool keep(Counter &counter, bool wanted) {
		if (!wanted) {
			if (counter.handle != nullptr) {
				remove_counter_(counter.handle);
				counter.handle = nullptr;
			}
			return false;
		}
		if (counter.handle != nullptr) {
			return true;
		}
		if (counter.outcome.failed()) {
			return false;
		}
		const PDH_STATUS status = add_counter_(query_, counter.path, 0, &counter.handle);
		if (status != ERROR_SUCCESS) {
			counter.handle = nullptr;
			const bool missing = status == static_cast<PDH_STATUS>(PDH_CSTATUS_NO_OBJECT) ||
					status == static_cast<PDH_STATUS>(PDH_CSTATUS_NO_COUNTER) ||
					status == static_cast<PDH_STATUS>(PDH_CSTATUS_NO_INSTANCE);
			counter.outcome.fail(missing ? CounterReason::COUNTER_MISSING : CounterReason::CALL_FAILED,
					static_cast<std::int64_t>(status));
			return false;
		}
		counter.outcome.succeed();
		return true;
	}

	/// Collects every counter in the query: the status Windows gave.
	PDH_STATUS collect() { return collect_(query_); }

	/// The value of `counter` in percent, into `reading`'s `id`: not read yet where its rate has no span yet.
	void read_percent(const Counter &counter, CounterId id, CounterReading &reading) {
		PDH_FMT_COUNTERVALUE value{};
		const PDH_STATUS status = value_(counter.handle, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &value);
		if (status == static_cast<PDH_STATUS>(PDH_INVALID_DATA) ||
				value.CStatus == static_cast<DWORD>(PDH_CSTATUS_INVALID_DATA)) {
			reading.fail(id, CounterReason::NOT_READ_YET);
		} else if (status != ERROR_SUCCESS) {
			reading.fail(id, CounterReason::CALL_FAILED, static_cast<std::int64_t>(status));
		} else {
			reading.set(id, std::clamp(value.doubleValue, 0.0, 100.0));
		}
	}

	/// Adds every instance of the wildcard `counter` to `load`: how the read went. The instances are read into a
	/// buffer that keeps its room and only grows.
	EngineArrayRead read_instances(const Counter &counter, GpuEngineLoad &load) {
		DWORD count = 0;
		const PDH_STATUS status = read_growing_array(items_, static_cast<PDH_STATUS>(PDH_MORE_DATA), ARRAY_ATTEMPTS,
				[&](std::uint32_t &bytes, PDH_FMT_COUNTERVALUE_ITEM_W *buffer) {
					DWORD size = bytes;
					const PDH_STATUS result =
							array_(counter.handle, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, buffer);
					bytes = static_cast<std::uint32_t>(size);
					return result;
				});
		if (status != ERROR_SUCCESS) {
			return array_failure(status);
		}
		EngineArrayRead read;
		// The items fill the front of the buffer, their names after them.
		const std::size_t items = std::min<std::size_t>(count, items_.size());
		for (std::size_t index = 0; index < items; ++index) {
			const PDH_FMT_COUNTERVALUE_ITEM_W &item = items_[index];
			if (item.FmtValue.CStatus != static_cast<DWORD>(PDH_CSTATUS_VALID_DATA) &&
					item.FmtValue.CStatus != static_cast<DWORD>(PDH_CSTATUS_NEW_DATA)) {
				read.every_valid = false;
				continue;
			}
			load.add(item.szName != nullptr ? std::wstring_view(item.szName) : std::wstring_view(),
					item.FmtValue.doubleValue);
		}
		return read;
	}

	/// The read of the instances a PDH call's failure `status` gives (a collection's or the array's).
	static EngineArrayRead array_failure(PDH_STATUS status) {
		EngineArrayRead read;
		read.platform_status = static_cast<std::int64_t>(status);
		if (status == static_cast<PDH_STATUS>(PDH_INVALID_DATA)) {
			read.status = EngineArrayStatus::NO_SPAN_YET;
		} else if (status == static_cast<PDH_STATUS>(PDH_NO_DATA)) {
			read.status = EngineArrayStatus::NO_DATA;
		} else {
			read.status = EngineArrayStatus::CALL_FAILED;
		}
		return read;
	}

	void close() {
		if (query_ != nullptr) {
			close_query_(query_);
			query_ = nullptr;
		}
		library_.free();
	}

	/// Forgets every counter's handle as the query closes (closing it removes them).
	static void forget(Counter &counter) {
		counter.handle = nullptr;
		counter.outcome = Outcome{};
	}

private:
	SystemLibrary library_;
	PDH_HQUERY query_ = nullptr;
	decltype(&PdhOpenQueryW) open_query_ = nullptr;
	decltype(&PdhAddEnglishCounterW) add_counter_ = nullptr;
	decltype(&PdhRemoveCounter) remove_counter_ = nullptr;
	decltype(&PdhCollectQueryData) collect_ = nullptr;
	decltype(&PdhGetFormattedCounterValue) value_ = nullptr;
	decltype(&PdhGetFormattedCounterArrayW) array_ = nullptr;
	decltype(&PdhCloseQuery) close_query_ = nullptr;
	std::vector<PDH_FMT_COUNTERVALUE_ITEM_W> items_;
};

/// The displays that no graphics card drives. Windows lists a virtual display (of a program for remote work, or of one
/// that adds a screen) as an adapter with the name of the card that draws for it, but such an adapter draws nothing.
class VirtualDisplays {
public:
	/// Whether the adapter `luid` only shows pictures. False where Windows does not say, so that nothing is guessed.
	bool has(const LUID &luid) {
		if (!library_.load(L"gdi32.dll")) {
			return false;
		}
		const auto open = library_.function<decltype(&D3DKMTOpenAdapterFromLuid)>("D3DKMTOpenAdapterFromLuid");
		const auto query = library_.function<decltype(&D3DKMTQueryAdapterInfo)>("D3DKMTQueryAdapterInfo");
		const auto close = library_.function<decltype(&D3DKMTCloseAdapter)>("D3DKMTCloseAdapter");
		D3DKMT_OPENADAPTERFROMLUID adapter{};
		adapter.AdapterLuid = luid;
		if (library_.outcome.failed() || !NT_SUCCESS(open(&adapter))) {
			return false;
		}
		D3DKMT_ADAPTERTYPE type{};
		D3DKMT_QUERYADAPTERINFO question{};
		question.hAdapter = adapter.hAdapter;
		question.Type = KMTQAITYPE_ADAPTERTYPE;
		question.pPrivateDriverData = &type;
		question.PrivateDriverDataSize = sizeof(type);
		const bool is_known = NT_SUCCESS(query(&question));
		const D3DKMT_CLOSEADAPTER done{ adapter.hAdapter };
		close(&done);
		return is_known && type.RenderSupported == 0;
	}

private:
	SystemLibrary library_;
};

/// The graphics adapter the engine renders with, found among DXGI's by its name: the one adapter of that name that can
/// render, never a guess between two (`OnlyMatch`; two cards of one model have the same name, and the engine names no other mark of
/// its adapter). Its video memory interface, its LUID (which the engines' instances name) and its dedicated memory.
class DxgiAdapter {
public:
	/// Finds the adapter the engine names `name` at the first call for that name; false (with why in `outcome`)
	/// where it could not.
	bool find(std::wstring_view name) {
		if (outcome.tried && name == found_for_) {
			return !outcome.failed();
		}
		adapter_.Reset();
		found_for_.assign(name);
		outcome = Outcome{};
		if (factory_ == nullptr && !open_factory()) {
			return false;
		}
		OnlyMatch<UINT> match;
		VirtualDisplays displays;
		ComPtr<IDXGIAdapter1> candidate;
		for (UINT index = 0; SUCCEEDED(factory_->EnumAdapters1(index, candidate.ReleaseAndGetAddressOf())); ++index) {
			DXGI_ADAPTER_DESC1 description{};
			if (SUCCEEDED(candidate->GetDesc1(&description)) && same_adapter_name(description.Description, name) &&
					!displays.has(description.AdapterLuid)) {
				match.match(index);
			}
		}
		const std::optional<UINT> chosen = match.chosen();
		DXGI_ADAPTER_DESC1 description{};
		// The adapters can change between the walk and here: the chosen one is taken again, and still the engine's.
		if (!chosen.has_value() || FAILED(factory_->EnumAdapters1(*chosen, candidate.ReleaseAndGetAddressOf())) ||
				FAILED(candidate->GetDesc1(&description)) || !same_adapter_name(description.Description, name)) {
			outcome.fail(CounterReason::NO_ADAPTER_MATCH, 0);
			return false;
		}
		const HRESULT result = candidate.As(&adapter_);
		if (FAILED(result)) {
			outcome.fail(CounterReason::INTERFACE_MISSING, static_cast<std::int64_t>(result));
			return false;
		}
		luid_ = AdapterLuid{ static_cast<std::uint32_t>(description.AdapterLuid.HighPart),
			description.AdapterLuid.LowPart };
		dedicated_ = static_cast<std::int64_t>(description.DedicatedVideoMemory);
		outcome.succeed();
		return true;
	}

	/// The adapter's local video memory in use by this process and its budget, into `reading` where `mask` asks.
	void read_memory(CounterMask mask, CounterReading &reading) {
		if ((mask & (mask_of(CounterId::VIDEO_MEMORY_USED) | mask_of(CounterId::VIDEO_MEMORY_BUDGET))) != 0) {
			DXGI_QUERY_VIDEO_MEMORY_INFO info{};
			const HRESULT result = adapter_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info);
			for (const CounterId id : { CounterId::VIDEO_MEMORY_USED, CounterId::VIDEO_MEMORY_BUDGET }) {
				if ((mask & mask_of(id)) == 0) {
					continue;
				}
				if (FAILED(result)) {
					reading.fail(id, CounterReason::CALL_FAILED, static_cast<std::int64_t>(result));
				} else {
					reading.set(id, static_cast<double>(id == CounterId::VIDEO_MEMORY_USED ? info.CurrentUsage :
																						 info.Budget));
				}
			}
		}
		if ((mask & mask_of(CounterId::VIDEO_MEMORY_TOTAL)) != 0) {
			if (dedicated_ > 0) {
				reading.set(CounterId::VIDEO_MEMORY_TOTAL, static_cast<double>(dedicated_));
			} else {
				reading.fail(CounterId::VIDEO_MEMORY_TOTAL, CounterReason::DRIVER_GIVES_NONE);
			}
		}
	}

	AdapterLuid luid() const { return luid_; }

	void close() {
		adapter_.Reset();
		factory_.Reset();
		library_.free();
		found_for_.clear();
		outcome = Outcome{};
	}

	Outcome outcome;

private:
	bool open_factory() {
		using CreateFactory = HRESULT(WINAPI *)(REFIID, void **);
		if (!library_.load(L"dxgi.dll")) {
			outcome = library_.outcome;
			return false;
		}
		const auto create = library_.function<CreateFactory>("CreateDXGIFactory1");
		if (create == nullptr) {
			outcome = library_.outcome;
			return false;
		}
		const HRESULT result = create(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(factory_.GetAddressOf()));
		if (FAILED(result)) {
			factory_.Reset();
			outcome.fail(CounterReason::CALL_FAILED, static_cast<std::int64_t>(result));
			return false;
		}
		return true;
	}

	SystemLibrary library_;
	ComPtr<IDXGIFactory1> factory_;
	ComPtr<IDXGIAdapter3> adapter_;
	/// The engine's name the adapter was looked for by, kept to look again only when it changes.
	std::wstring found_for_;
	AdapterLuid luid_;
	std::int64_t dedicated_ = 0;
};

} // namespace

struct CounterPlatform::State {
	ProcessShare process_share;
	std::int64_t cores = static_cast<std::int64_t>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
	PdhQuery pdh;
	PdhQuery::Counter machine_cpu{ MACHINE_CPU_PATH };
	PdhQuery::Counter gpu_engines{ GPU_ENGINE_PATH };
	DxgiAdapter adapter;
	GpuEngineLoad engine_load;

	void read_process_cpu(CounterReading &reading) {
		FILETIME created{};
		FILETIME exited{};
		FILETIME kernel{};
		FILETIME user{};
		if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) == FALSE) {
			reading.fail(CounterId::PROCESS_CPU, CounterReason::CALL_FAILED, last_error());
			return;
		}
		const double share = process_share.next(ticks_of(kernel) + ticks_of(user), wall_ticks(), cores);
		if (!std::isnan(share)) {
			reading.set(CounterId::PROCESS_CPU, share);
		} else {
			reading.fail(CounterId::PROCESS_CPU, CounterReason::NOT_READ_YET);
		}
	}

	void read_process_memory(CounterMask mask, CounterReading &reading) {
		PROCESS_MEMORY_COUNTERS_EX counters{};
		const bool read = process_memory(counters);
		const std::int64_t status = read ? 0 : last_error();
		for (const CounterId id : { CounterId::PROCESS_PRIVATE, CounterId::PROCESS_RESIDENT }) {
			if ((mask & mask_of(id)) == 0) {
				continue;
			}
			if (!read) {
				reading.fail(id, CounterReason::CALL_FAILED, status);
			} else {
				reading.set(id, static_cast<double>(id == CounterId::PROCESS_PRIVATE ? counters.PrivateUsage :
																					  counters.WorkingSetSize));
			}
		}
	}

	/// Finds the engine's adapter for the adapter counters of `mask`; false, with each of them failed, where it could
	/// not be.
	bool find_adapter(CounterMask mask, std::wstring_view name, CounterReading &reading) {
		if (name.empty()) {
			reading.fail_all(mask, CounterReason::NO_RENDERING_ADAPTER);
			return false;
		}
		if (!adapter.find(name)) {
			reading.fail_all(mask, adapter.outcome.reason, adapter.outcome.status);
			return false;
		}
		return true;
	}

	/// The PDH counters of `mask`: the machine's processor use, and the engines' load where the adapter is found.
	void read_pdh(CounterMask mask, bool engines, CounterReading &reading) {
		const CounterMask engine_mask = engines ? mask & GPU_LOADS : 0;
		const CounterMask pdh_mask = mask & (mask_of(CounterId::MACHINE_CPU) | engine_mask);
		if (pdh_mask == 0) {
			// Nothing of the query is read: its counters leave it, so a later read starts their spans afresh.
			pdh.keep(machine_cpu, false);
			pdh.keep(gpu_engines, false);
			return;
		}
		if (!pdh.open()) {
			reading.fail_all(pdh_mask, pdh.outcome().reason, pdh.outcome().status);
			return;
		}
		const bool machine = pdh.keep(machine_cpu, (pdh_mask & mask_of(CounterId::MACHINE_CPU)) != 0);
		const bool gpu = pdh.keep(gpu_engines, engine_mask != 0);
		constexpr std::array LOADS{ CounterId::GPU_LOAD, CounterId::GPU_LOAD_OTHERS };
		const auto put_loads = [&](const EngineArrayRead &read) {
			for (const CounterId id : LOADS) {
				if ((engine_mask & mask_of(id)) != 0) {
					put_gpu_load(read, engine_load, id, reading);
				}
			}
		};
		const auto unread = [&](const PdhQuery::Counter &counter, CounterId id, bool in_query) {
			if ((pdh_mask & mask_of(id)) != 0 && !in_query) {
				reading.fail(id, counter.outcome.reason, counter.outcome.status);
			}
		};
		unread(machine_cpu, CounterId::MACHINE_CPU, machine);
		for (const CounterId id : LOADS) {
			unread(gpu_engines, id, gpu);
		}
		if (!machine && !gpu) {
			return;
		}
		const PDH_STATUS status = pdh.collect();
		if (status != ERROR_SUCCESS) {
			if (machine) {
				reading.fail(CounterId::MACHINE_CPU, CounterReason::CALL_FAILED, static_cast<std::int64_t>(status));
			}
			if (gpu) {
				put_loads(PdhQuery::array_failure(status));
			}
			return;
		}
		if (machine) {
			pdh.read_percent(machine_cpu, CounterId::MACHINE_CPU, reading);
		}
		if (gpu) {
			engine_load.begin(adapter.luid(), GetCurrentProcessId());
			put_loads(pdh.read_instances(gpu_engines, engine_load));
		}
	}

	void close() {
		pdh.close();
		PdhQuery::forget(machine_cpu);
		PdhQuery::forget(gpu_engines);
		adapter.close();
	}
};

CounterPlatform::CounterPlatform() : state_(std::make_unique<State>()) {}

CounterPlatform::~CounterPlatform() {
	close();
}

void CounterPlatform::read(const CounterRequest &request, CounterReading &reading) {
	State &state = *state_;
	const CounterMask mask = request.mask;
	if ((mask & mask_of(CounterId::PROCESS_CPU)) != 0) {
		state.read_process_cpu(reading);
	}
	if ((mask & (mask_of(CounterId::PROCESS_PRIVATE) | mask_of(CounterId::PROCESS_RESIDENT))) != 0) {
		state.read_process_memory(mask, reading);
	}
	const CounterMask adapter_mask = mask & ADAPTER_COUNTERS;
	const bool adapter_found = adapter_mask != 0 && state.find_adapter(adapter_mask, request.adapter_name, reading);
	if (adapter_found) {
		state.adapter.read_memory(adapter_mask, reading);
	}
	state.read_pdh(mask, adapter_found, reading);
}

void CounterPlatform::close() {
	state_->close();
}

std::int64_t private_bytes_now() {
	PROCESS_MEMORY_COUNTERS_EX counters{};
	return process_memory(counters) ? static_cast<std::int64_t>(counters.PrivateUsage) : -1;
}

// Only heaps that live as long as the process are read: its default heap, and the C runtimes'. Windows lists every heap
// (GetProcessHeaps), but another library may destroy one of its own while it is read, which Windows leaves undefined.
// Windows 10 before build 20348 has no HeapSummary, so the function is looked up, never linked.
std::int64_t heap_bytes_now() {
	const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
	const FARPROC found = kernel != nullptr ? GetProcAddress(kernel, "HeapSummary") : nullptr;
	if (found == nullptr) {
		return -1;
	}
	const auto summary = reinterpret_cast<decltype(&HeapSummary)>(reinterpret_cast<void *>(found));
	const SystemRuntimeHeap runtime;
	const std::array<HANDLE, 3> heaps{ GetProcessHeap(), reinterpret_cast<HANDLE>(_get_heap_handle()),
		runtime.is_loaded() ? runtime.heap() : GetProcessHeap() };
	std::int64_t total = 0;
	for (auto heap = heaps.begin(); heap != heaps.end(); ++heap) {
		if (std::find(heaps.begin(), heap, *heap) != heap) {
			continue; // Two runtimes can share a heap.
		}
		const std::int64_t bytes = allocated_bytes(summary, *heap);
		if (bytes < 0) {
			return -1;
		}
		total += bytes;
	}
	return total;
}

ProcessUse read_process(std::int64_t pid) {
	ProcessUse use;
	if (pid <= 0 || pid > static_cast<std::int64_t>(std::numeric_limits<DWORD>::max())) {
		use.reason = CounterReason::CALL_FAILED;
		use.status = ERROR_INVALID_PARAMETER;
		return use;
	}
	HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
	if (process == nullptr) {
		use.reason = CounterReason::CALL_FAILED;
		use.status = last_error();
		return use;
	}
	FILETIME created{};
	FILETIME exited{};
	FILETIME kernel{};
	FILETIME user{};
	IO_COUNTERS io{};
	if (GetProcessTimes(process, &created, &exited, &kernel, &user) == FALSE ||
			GetProcessIoCounters(process, &io) == FALSE) {
		use.reason = CounterReason::CALL_FAILED;
		use.status = last_error();
	} else {
		use.processor_seconds =
				static_cast<double>(ticks_of(kernel) + ticks_of(user)) / static_cast<double>(TICKS_PER_SECOND);
		use.operations = static_cast<std::int64_t>(io.ReadOperationCount + io.WriteOperationCount +
				io.OtherOperationCount);
		use.reason = CounterReason::AVAILABLE;
	}
	CloseHandle(process);
	return use;
}

} // namespace gubbins::counters
