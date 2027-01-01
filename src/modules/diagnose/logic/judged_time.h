#pragma once

#include <algorithm>
#include <cstdint>

#include "modules/diagnose/logic/rule_engine.h"

namespace gubbins::diagnose {

/// For how long the rules judged the game. Time in which they judged nothing (nobody wore the headset, say) does not
/// count, and a load of the rules empties the windows of their slopes.
class JudgedTime {
public:
	void start() { since_start_usec_ = since_load_usec_ = 0; }
	void load() { since_load_usec_ = 0; }
	/// The sustain windows begin again (`RuleEngine::restart_sustains`).
	void restart_sustains() { since_start_usec_ = 0; }
	/// One evaluation over a window of `usec`.
	void add(std::int64_t usec) {
		since_start_usec_ += usec;
		since_load_usec_ += usec;
	}

	/// Whether the figures were read since the rules were loaded: before that, none has a value, and that says nothing.
	bool has_figures() const { return since_load_usec_ > 0; }

	/// How much longer a rule with `needs` must watch before it can raise anything, with an evaluation every
	/// `interval_usec`.
	std::int64_t left_usec(const RuleNeeds &needs, std::int64_t interval_usec) const {
		// A slope needs one evaluation more than its window has, because it lies between the first one and the last.
		const bool has_slope = needs.slope_usec > 0;
		const std::int64_t whole = std::max(needs.sustain_usec + (has_slope ? needs.slope_usec + interval_usec : 0), interval_usec);
		const std::int64_t of_slope = has_slope ? whole - since_load_usec_ : 0;
		const std::int64_t of_sustain = (has_slope ? needs.sustain_usec : whole) - since_start_usec_;
		return std::max<std::int64_t>({ of_slope, of_sustain, 0 });
	}

private:
	/// Since the start, or since the sustain windows began again.
	std::int64_t since_start_usec_ = 0;
	std::int64_t since_load_usec_ = 0;
};

} // namespace gubbins::diagnose
