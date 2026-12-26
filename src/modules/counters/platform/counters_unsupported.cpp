// The reader of the counters on a platform with none: every counter answers that the platform has no reader of it.
#include "modules/counters/platform/counters_platform.h"

namespace gubbins::counters {

struct CounterPlatform::State {};

CounterPlatform::CounterPlatform() : state_(std::make_unique<State>()) {}

CounterPlatform::~CounterPlatform() = default;

void CounterPlatform::read(const CounterRequest &request, CounterReading &reading) {
	reading.fail_all(request.mask, CounterReason::PLATFORM_UNSUPPORTED);
}

void CounterPlatform::close() {}

std::int64_t private_bytes_now() {
	return -1;
}

std::int64_t heap_bytes_now() {
	return -1;
}

ProcessUse read_process(std::int64_t /*pid*/) {
	ProcessUse use;
	use.reason = CounterReason::PLATFORM_UNSUPPORTED;
	return use;
}

} // namespace gubbins::counters
