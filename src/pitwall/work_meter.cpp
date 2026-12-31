#include "pitwall/work_meter.h"

namespace gubbins::pitwall {

void WorkMeter::add(const ProcessWork &work, Time now) {
	const auto span = std::chrono::duration_cast<std::chrono::nanoseconds>(now - looked_);
	if (span < SPAN) {
		return;
	}
	// A process that is gone may take its part of the sum with it.
	const std::uint64_t read = work.read_bytes > work_.read_bytes ? work.read_bytes - work_.read_bytes : 0;
	const bool is_busy = (work.processor - work_.processor) * 100 >= span * BUSY_PARTS_OF_100 ||
			static_cast<double>(read) >= std::chrono::duration<double>(span).count() * BUSY_BYTES_A_SECOND;
	work_ = work;
	has_looked_ = true;
	looked_ = now;
	busy_ = is_busy ? now : busy_;
}

} // namespace gubbins::pitwall
