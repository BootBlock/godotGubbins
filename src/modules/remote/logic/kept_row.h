#pragma once

#include <cstdint>
#include <optional>

namespace gubbins::remote {

/// The row that a watch on the budgets judges. Where the rate of the screen decides, and the kept rate is from before the row,
/// the row waits for a new one: the game may have just come to a slower screen, whose wait is no cost. There is room for one
/// row, and each is noted once.
class KeptRow {
public:
	/// A row that ends at `usec` is to be judged. The last one must be noted.
	void begin(std::int64_t usec) {
		usec_ = usec;
	}
	/// Whether a row is still to be judged.
	bool is_there() const { return usec_.has_value(); }
	/// Judges the row, if one is there, or lets it wait. `work_out()` works its values out with the kept rate, and answers
	/// whether another rate could change them. `is_known(usec)` tells whether the kept rate is from `usec` or later, and asks for
	/// such a one. `note(usec)` takes the values.
	template <typename WorkOut, typename IsKnown, typename Note>
	void judge(WorkOut &&work_out, IsKnown &&is_known, Note &&note) {
		if (!is_there()) {
			return;
		}
		if (waits_ || work_out()) {
			waits_ = !is_known(*usec_);
			if (waits_) {
				return;
			}
			// The rate that is known now can be newer than the one that the values have.
			work_out();
		}
		end(note);
	}
	/// Judges a row that still waits with the rate that is kept, because its values end now. A row that `judge` never saw does not
	/// wait: it is lost, so that a caller who forgets to judge shows in the totals.
	template <typename WorkOut, typename Note>
	void judge_now(WorkOut &&work_out, Note &&note) {
		if (waits_) {
			work_out();
			end(note);
		}
	}

private:
	template <typename Note>
	void end(Note &note) {
		note(*usec_);
		usec_.reset();
		waits_ = false;
	}

	std::optional<std::int64_t> usec_;
	bool waits_ = false;
};

} // namespace gubbins::remote
