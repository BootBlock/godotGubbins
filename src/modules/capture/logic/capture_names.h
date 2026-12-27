#pragma once

#include <string>
#include <vector>

namespace gubbins::capture {

/// The names an export of a capture writes, copied on the main thread with the capture: each scope's by its id (every
/// id, `OVERFLOW_SCOPE`'s included), each thread's by its place among the recording's threads, each counter's id
/// (`draw_calls`), in the capture's order of counters, and each GPU pass's path by the number its spans have.
struct CaptureNames {
	std::vector<std::string> scopes;
	std::vector<std::string> threads;
	std::vector<std::string> counters;
	std::vector<std::string> gpu_passes;
};

} // namespace gubbins::capture
