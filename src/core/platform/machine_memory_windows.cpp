#include "core/platform/machine_memory.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <psapi.h>

namespace gubbins::machine_memory {

logic::MemoryReading read() {
	PERFORMANCE_INFORMATION info{};
	info.cb = sizeof(info);
	if (GetPerformanceInfo(&info, sizeof(info)) == FALSE) {
		return {};
	}
	// Each figure is a count of pages.
	const auto bytes = [&info](SIZE_T pages) { return static_cast<std::int64_t>(pages * info.PageSize); };
	const SIZE_T commit_free = info.CommitLimit > info.CommitTotal ? info.CommitLimit - info.CommitTotal : 0;
	return logic::MemoryReading::of(
			bytes(info.PhysicalTotal), bytes(info.PhysicalAvailable), bytes(info.CommitLimit), bytes(commit_free));
}

} // namespace gubbins::machine_memory
