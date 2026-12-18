#include "modules/capture/logic/thread_scopes.h"

namespace gubbins::capture {

void ThreadScopes::restart(std::uint32_t generation) {
	generation_ = generation;
	depth_ = 0;
	beyond_ = 0;
	passing_over_ = true;
}

void ThreadScopes::begin(ScopeId id, std::int64_t usec) {
	passing_over_ = false;
	if (depth_ == MAX_DEPTH) {
		++beyond_;
		count(too_deep_);
		return;
	}
	stack_[depth_++] = Open{ usec, id };
}

void ThreadScopes::end(std::int64_t usec) {
	if (beyond_ > 0) {
		--beyond_;
		return;
	}
	if (depth_ == 0) {
		if (!passing_over_) {
			count(unmatched_ends_);
		}
		return;
	}
	const Open &open = stack_[--depth_];
	ScopeSpan span;
	span.start_usec = open.start_usec;
	span.end_usec = usec;
	span.generation = generation_;
	span.id = open.id;
	span.depth = static_cast<std::uint8_t>(depth_);
	for (std::size_t level = 0; level < depth_; ++level) {
		if (stack_[level].id == open.id) {
			span.nested_in_self = true;
			break;
		}
	}
	if (!ring_.push(span)) {
		count(dropped_);
	}
}

} // namespace gubbins::capture
