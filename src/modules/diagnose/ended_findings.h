#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>

#include <godot_cpp/classes/ref.hpp>

#include "modules/diagnose/gubbins_finding.h"

namespace gubbins {

/// The last findings of a diagnosis that ended, the newest first, and how many older ones it let go.
class EndedFindings {
public:
	static constexpr std::size_t MOST = 20;

	void add(const godot::Ref<GubbinsFinding> &finding) {
		kept_.push_front(finding);
		if (kept_.size() > MOST) {
			kept_.pop_back();
			++dropped_;
		}
	}
	const std::deque<godot::Ref<GubbinsFinding>> &kept() const { return kept_; }
	std::int64_t dropped() const { return dropped_; }

private:
	std::deque<godot::Ref<GubbinsFinding>> kept_;
	std::int64_t dropped_ = 0;
};

} // namespace gubbins
