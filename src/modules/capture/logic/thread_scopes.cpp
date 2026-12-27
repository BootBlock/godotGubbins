#include "modules/capture/logic/thread_scopes.h"

namespace gubbins::capture {

void ThreadScopes::restart(std::uint32_t generation) {
	generation_ = generation;
	depth_ = 0;
	beyond_ = 0;
	step_ = FrameStep{};
}

void ThreadScopes::begin(ScopeId id, std::int64_t usec, std::uint64_t subject) {
	if (depth_ == MAX_DEPTH) {
		++beyond_;
		count(too_deep_);
		return;
	}
	stack_[depth_++] = Open{ usec, subject, 0, id, false };
}

void ThreadScopes::set_elements(std::uint32_t elements) {
	if (beyond_ > 0 || depth_ == 0) {
		return;
	}
	Open &open = stack_[depth_ - 1];
	open.elements = elements;
	open.has_elements = true;
}

void ThreadScopes::end_with(std::int64_t usec, std::uint32_t result_hash, const FrameStep &step) {
	std::uint8_t notes = span_notes::HAS_RESULT;
	if (step != step_) {
		notes = static_cast<std::uint8_t>(notes | span_notes::NEW_STEP);
	}
	if (step.in_physics) {
		notes = static_cast<std::uint8_t>(notes | span_notes::IN_PHYSICS);
	}
	if (finish(usec, result_hash, notes)) {
		step_ = step; // Only once the drain will be told of it.
	}
}

bool ThreadScopes::finish(std::int64_t usec, std::uint32_t result_hash, std::uint8_t notes) {
	if (beyond_ > 0) {
		--beyond_;
		return false;
	}
	if (depth_ == 0) {
		if (before_ == OpenBefore::NOTHING) {
			count(unmatched_ends_);
		}
		return false;
	}
	const Open &open = stack_[--depth_];
	ScopeSpan span;
	span.start_usec = open.start_usec;
	span.end_usec = usec;
	span.subject = open.subject;
	span.generation = generation_;
	span.result_hash = result_hash;
	span.elements = open.elements;
	span.id = open.id;
	span.depth = static_cast<std::uint8_t>(depth_);
	span.notes = notes;
	if (open.has_elements) {
		span.notes = static_cast<std::uint8_t>(span.notes | span_notes::HAS_ELEMENTS);
	}
	for (std::size_t level = 0; level < depth_; ++level) {
		if (stack_[level].id == open.id) {
			span.notes = static_cast<std::uint8_t>(span.notes | span_notes::NESTED_IN_SELF);
			break;
		}
	}
	if (!ring_.push(span)) {
		count(dropped_);
		return false;
	}
	return true;
}

} // namespace gubbins::capture
