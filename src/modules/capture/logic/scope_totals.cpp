#include "modules/capture/logic/scope_totals.h"

#include <limits>

namespace gubbins::capture {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

} // namespace

void ScopeTotals::add(const ScopeSpan &span, const SpanNotes &notes) {
	if (calls_[span.id] == 0) {
		touched_[touched_count_++] = span.id;
	}
	++calls_[span.id];
	if (!span.nested_in_self()) {
		ms_[span.id] += span.ms();
	}
	notes_[span.id].add(span, notes);
}

void ScopeTotals::clear() {
	for (std::size_t index = 0; index < touched_count_; ++index) {
		ms_[touched_[index]] = 0.0;
		calls_[touched_[index]] = 0;
		notes_[touched_[index]] = NoteCounts{};
		own_[touched_[index]] = OwnTime{};
	}
	touched_count_ = 0;
}

void ScopeWindows::watch(ScopeId id, bool with_notes) {
	if (windows_[id] == nullptr) {
		windows_[id] = std::make_unique<Window>(frames_);
		watched_.push_back(id);
	}
	Window &window = *windows_[id];
	window.readers.acquire();
	if (with_notes) {
		if (window.notes == nullptr) {
			window.notes = std::make_unique<Notes>(frames_);
		}
		window.notes->readers.acquire();
	}
}

bool ScopeWindows::unwatch(ScopeId id, bool with_notes) {
	if (windows_[id] == nullptr) {
		return false;
	}
	Window &window = *windows_[id];
	bool notes_gone = false;
	if (with_notes && window.notes != nullptr && window.notes->readers.release() == logic::ProbeChange::TURNED_OFF) {
		window.notes.reset();
		notes_gone = true;
	}
	if (window.readers.release() == logic::ProbeChange::TURNED_OFF) {
		windows_[id].reset();
		std::erase(watched_, id);
	}
	return notes_gone;
}

void ScopeWindows::add_call(const ScopeSpan &span, std::int64_t own_usec) {
	if (span.has_elements() && notes_watched(span.id)) {
		windows_[span.id]->notes->fit.add(span.elements, static_cast<double>(own_usec) / 1000.0);
	}
}

void ScopeWindows::push(const ScopeTotals &frame) {
	for (const ScopeId id : watched_) {
		Window &window = *windows_[id];
		window.ms.push(static_cast<float>(frame.ms(id)));
		window.calls.push(static_cast<float>(frame.calls(id)));
		window.own.push(frame.own(id));
		window.ran.push({ frame.calls(id) > 0 ? 1 : 0 });
		if (window.notes != nullptr) {
			window.notes->window.push(frame.notes(id));
		}
	}
}

void ScopeWindows::clear() {
	for (const ScopeId id : watched_) {
		Window &window = *windows_[id];
		window.ms.clear();
		window.calls.clear();
		window.own.clear();
		window.ran.clear();
		if (window.notes != nullptr) {
			window.notes->window.clear();
			window.notes->fit.clear();
		}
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

double ScopeWindows::active_ms(ScopeId id) const {
	const std::int64_t ran = frames(id) > 0 ? windows_[id]->ran.sum().frames : 0;
	return ran > 0 ? mean_ms(id) * static_cast<double>(frames(id)) / static_cast<double>(ran) : NOT_MEASURED;
}

double ScopeWindows::worst_ms(ScopeId id) const {
	return frames(id) > 0 ? static_cast<double>(windows_[id]->ms.worst()) : NOT_MEASURED;
}

double ScopeWindows::mean_own_ms(ScopeId id) const {
	if (frames(id) == 0) {
		return NOT_MEASURED;
	}
	const Window &window = *windows_[id];
	if (window.own.sum().calls == 0 && window.calls.worst() > 0.0F) {
		return NOT_MEASURED; // It ran, and never on the main thread.
	}
	return static_cast<double>(window.own.sum().usec) / 1000.0 / static_cast<double>(window.own.count());
}

double ScopeWindows::unseen_percent(ScopeId id) const {
	return notes_watched(id) ? windows_[id]->notes->window.unseen_percent() : NOT_MEASURED;
}

double ScopeWindows::unchanged_percent(ScopeId id) const {
	return notes_watched(id) ? windows_[id]->notes->window.unchanged_percent() : NOT_MEASURED;
}

double ScopeWindows::mean_elements(ScopeId id) const {
	return notes_watched(id) ? windows_[id]->notes->window.mean_elements() : NOT_MEASURED;
}

double ScopeWindows::scaling(ScopeId id) const {
	return notes_watched(id) ? windows_[id]->notes->fit.slope() : NOT_MEASURED;
}

} // namespace gubbins::capture
