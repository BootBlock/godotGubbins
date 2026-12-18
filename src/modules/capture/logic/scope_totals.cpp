#include "modules/capture/logic/scope_totals.h"

#include <limits>

namespace gubbins::capture {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

} // namespace

void ScopeTotals::add(const ScopeSpan &span) {
	if (calls_[span.id] == 0) {
		touched_[touched_count_++] = span.id;
	}
	++calls_[span.id];
	if (!span.nested_in_self) {
		ms_[span.id] += span.ms();
	}
}

void ScopeTotals::clear() {
	for (std::size_t index = 0; index < touched_count_; ++index) {
		ms_[touched_[index]] = 0.0;
		calls_[touched_[index]] = 0;
	}
	touched_count_ = 0;
}

void ScopeWindows::watch(ScopeId id) {
	if (windows_[id] == nullptr) {
		windows_[id] = std::make_unique<Window>(frames_);
		watched_.push_back(id);
	}
}

void ScopeWindows::push(const ScopeTotals &frame) {
	for (const ScopeId id : watched_) {
		windows_[id]->ms.push(static_cast<float>(frame.ms(id)));
		windows_[id]->calls.push(static_cast<float>(frame.calls(id)));
	}
}

void ScopeWindows::clear() {
	for (const ScopeId id : watched_) {
		windows_[id]->ms.clear();
		windows_[id]->calls.clear();
	}
}

std::size_t ScopeWindows::frames(ScopeId id) const {
	return windows_[id] != nullptr ? windows_[id]->ms.count() : 0;
}

double ScopeWindows::mean_ms(ScopeId id) const {
	return frames(id) > 0 ? windows_[id]->ms.mean() : NOT_MEASURED;
}

double ScopeWindows::mean_calls(ScopeId id) const {
	return frames(id) > 0 ? windows_[id]->calls.mean() : NOT_MEASURED;
}

} // namespace gubbins::capture
