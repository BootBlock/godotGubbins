#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

#include "core/logic/sustain.h"

namespace gubbins::remote {

/// Judges one figure against one budget over a run. A break begins once the figure is over its budget for `SUSTAIN_USEC`,
/// and ends once it is within it for as long. Only time in which the figure was measured counts, for all of it.
class BudgetJudge {
public:
	static constexpr std::int64_t SUSTAIN_USEC = 2'000'000;
	/// A row counts for no longer, so one long load is no break. Who wants to know of it watches the long frames.
	static constexpr std::int64_t MOST_ROW_USEC = 500'000;
	/// The share of the time that a figure may be over its budget in short spells and still be held. The work of other
	/// programs takes up to half as much where 30 % of the budget is free: measured in two scenes of games on a busy computer.
	/// `MOST_ROW_USEC` in all is never more than noise, because in a run of 10 s one row is over the share already.
	static constexpr double NOISE_SHARE = 0.01;

	/// What one row says of the figure.
	enum class Row : std::uint8_t {
		NOT_MEASURED,
		HIDDEN, ///< A wait may be in it, so nobody knows its cost. The time still counts as time of the run.
		WITHIN,
		OVER,
	};
	enum class Change : std::uint8_t {
		NONE,
		BROKEN, ///< A break began.
		MENDED, ///< It is over.
		LOST, ///< The figure is no longer measured, so nobody knows whether the break goes on.
	};
	/// What the whole run says.
	enum class Verdict : std::uint8_t {
		NOT_MEASURED,
		HELD,
		IN_SPELLS, ///< Over its budget again and again, and never long enough for a break.
		BROKEN, ///< At least once.
	};

	/// A figure that is read more seldom than its rows come needs a longer `sustain_usec`.
	explicit BudgetJudge(bool higher_is_worse = true, std::int64_t sustain_usec = SUSTAIN_USEC) : higher_is_worse_(higher_is_worse), sustain_usec_(sustain_usec) {}

	/// The row at `now_usec`, which covers the time since the last one. `value` counts only where the row is over.
	Change update(Row row, double value, std::int64_t now_usec) {
		const std::int64_t passed = last_usec_ == NO_ROW ? 0 : now_usec - last_usec_;
		const std::int64_t covered = std::min(passed, MOST_ROW_USEC);
		last_usec_ = row == Row::NOT_MEASURED ? NO_ROW : now_usec;
		passed_usec_ += row == Row::NOT_MEASURED ? 0 : passed;
		if (row == Row::NOT_MEASURED || row == Row::HIDDEN) {
			const bool was_open = is_open();
			has_hidden_ = has_hidden_ || row == Row::HIDDEN;
			sustain_.clear();
			spell_usec_ = 0;
			break_ = {};
			return was_open ? Change::LOST : Change::NONE;
		}
		const std::int64_t since = measured_usec_;
		measured_usec_ += covered;
		if (row == Row::OVER) {
			over_usec_ += covered;
			passed_over_usec_ += passed;
			has_cut_row_ = has_cut_row_ || passed > covered;
			spell_usec_ += covered;
			last_over_usec_ = now_usec;
			longest_usec_ = std::max(longest_usec_, spell_usec_);
			worst_ = worse(value, worst_);
			break_.began_usec = break_.began_usec == NO_ROW ? now_usec - covered : break_.began_usec;
			break_.worst = worse(value, break_.worst);
		} else {
			spell_usec_ = 0;
			break_ = is_open() ? break_ : Break{};
		}
		switch (sustain_.update(row == Row::OVER, since, measured_usec_, sustain_usec_)) {
			case trigger::FindingChange::RAISED:
				has_broken_ = true;
				return Change::BROKEN;
			case trigger::FindingChange::RESOLVED:
				break_ = {};
				return Change::MENDED;
			default:
				return Change::NONE;
		}
	}

	bool is_open() const { return sustain_.raised(); }
	/// A budget is held only where a break had the time to show.
	Verdict verdict() const {
		if (has_broken_) {
			return Verdict::BROKEN;
		}
		if (measured_usec_ < sustain_usec_) {
			return Verdict::NOT_MEASURED;
		}
		// Time that was hidden proves nothing, so the noise is a share of the measured time alone.
		const bool is_noise = over_usec_ <= MOST_ROW_USEC || static_cast<double>(over_usec_) <= NOISE_SHARE * static_cast<double>(measured_usec_);
		return is_noise ? Verdict::HELD : Verdict::IN_SPELLS;
	}
	std::int64_t measured_usec() const { return measured_usec_; }
	/// Of the measured and the hidden time, with the whole length of each row. So it is the least where some was hidden.
	double over_share() const { return passed_usec_ == 0 ? 0.0 : static_cast<double>(passed_over_usec_) / static_cast<double>(passed_usec_); }
	bool has_hidden() const { return has_hidden_; }
	/// It is 0 where the only row over the budget was the first one, whose length nobody knows. `worst` is there also then.
	std::int64_t over_usec() const { return over_usec_; }
	/// A row over the budget took longer than it counts for, so the times over it are the least.
	bool has_cut_row() const { return has_cut_row_; }
	/// Of the break that is open, or of the spell that may become one: when it began, and its worst value.
	std::int64_t break_began_usec() const { return break_.began_usec; }
	double break_worst() const { return break_.worst; }
	/// The last row over the budget, at which a break ended. That shows only later.
	std::int64_t last_over_usec() const { return last_over_usec_; }
	std::int64_t longest_usec() const { return longest_usec_; }
	/// The worst value of a row that was over the budget, or NAN.
	double worst() const { return worst_; }

private:
	static constexpr std::int64_t NO_ROW = -1;
	struct Break {
		std::int64_t began_usec = NO_ROW;
		double worst = std::numeric_limits<double>::quiet_NaN();
	};

	/// The worse one of `value` and `known`, which can be NAN.
	double worse(double value, double known) const { return !(higher_is_worse_ ? value <= known : value >= known) ? value : known; }

	/// Its clock is the measured time.
	trigger::Sustain sustain_;
	bool higher_is_worse_ = true;
	std::int64_t sustain_usec_ = SUSTAIN_USEC;
	bool has_broken_ = false;
	bool has_cut_row_ = false;
	bool has_hidden_ = false;
	std::int64_t last_usec_ = NO_ROW;
	std::int64_t last_over_usec_ = NO_ROW;
	std::int64_t measured_usec_ = 0;
	/// With the whole length of each row, and not only what it counts for.
	std::int64_t passed_usec_ = 0;
	std::int64_t passed_over_usec_ = 0;
	std::int64_t over_usec_ = 0;
	std::int64_t spell_usec_ = 0;
	std::int64_t longest_usec_ = 0;
	double worst_ = std::numeric_limits<double>::quiet_NaN();
	Break break_;
};

} // namespace gubbins::remote
