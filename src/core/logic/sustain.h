#pragma once

#include <cstdint>
#include <limits>

namespace gubbins::trigger {

/// What one evaluation did to a rule's finding.
enum class FindingChange : std::uint8_t {
	NONE,
	RAISED,
	RESOLVED,
	/// A resolved finding's verify clause has held for its sustain window: the fix is confirmed.
	VERIFIED,
};

/// Whether a rule's finding stands, from its trigger's answer at each evaluation: raised once the trigger has held for
/// its sustain window, and resolved once it has not held for that long. Each evaluation covers a window of time (from
/// `window_start_usec` to `now_usec`), so a run of answers counts from the start of its first window: with windows of
/// 1 s, `for 2s` raises at the second window in a row that holds, and a sustain of 0 at the first. One window the
/// other way breaks a run, so a single spike neither raises a finding nor resolves one.
class Sustain {
public:
	/// Takes the trigger's answer over the window from `window_start_usec` to `now_usec`, against a sustain window of
	/// `sustain_usec`, and answers what changed.
	FindingChange update(bool holds, std::int64_t window_start_usec, std::int64_t now_usec, std::int64_t sustain_usec) {
		if (holds == raised_) {
			run_start_usec_ = NO_RUN;
			return FindingChange::NONE;
		}
		if (run_start_usec_ == NO_RUN) {
			run_start_usec_ = window_start_usec;
		}
		if (now_usec - run_start_usec_ < sustain_usec) {
			return FindingChange::NONE;
		}
		raised_ = holds;
		run_start_usec_ = NO_RUN;
		if (raised_) {
			raised_at_usec_ = now_usec;
		}
		return raised_ ? FindingChange::RAISED : FindingChange::RESOLVED;
	}

	/// Whether the finding stands.
	bool raised() const { return raised_; }
	/// When it was last raised (the evaluation's `now_usec`), or -1 before it ever was.
	std::int64_t raised_at_usec() const { return raised_at_usec_; }

	/// Begins the run again, and keeps the finding: after time in which nothing was judged.
	void break_run() { run_start_usec_ = NO_RUN; }
	/// Forgets everything: no finding, no run.
	void clear() { *this = Sustain{}; }

private:
	static constexpr std::int64_t NO_RUN = std::numeric_limits<std::int64_t>::min();

	bool raised_ = false;
	/// The start of the run of windows answering against the finding's state, or NO_RUN.
	std::int64_t run_start_usec_ = NO_RUN;
	std::int64_t raised_at_usec_ = -1;
};

} // namespace gubbins::trigger
