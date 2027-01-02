#include "modules/remote/logic/budget_texts.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace gubbins::remote {

namespace {

using Verdict = BudgetJudge::Verdict;

/// A figure that was measured for a smaller share of the time that the line names has its own time in it.
constexpr double WHOLE_SHARE = 0.9;
/// From this share on, the line says that the game asked not to be judged.
constexpr double REFUSED_SHARE = 0.1;

constexpr std::array<const char *, static_cast<std::size_t>(NotJudged::COUNT)> REASONS{
	"it has no value",
	"the watch does not judge yet, see `after_s`",
	"the game has no window",
	"the window is minimised",
	"the game draws only what changes",
	"an experiment changes the game",
	"the game does not run at its own speed",
	"the game is paused by Pitwall",
	"the game asked not to be judged",
	"the wait for the frame cap hides it",
	"it has no budget any more",
	"its budget changed too often",
	"not judged for long enough",
};

std::string time_text(std::int64_t usec) {
	const std::int64_t seconds = usec / 1'000'000;
	return (seconds >= 60 ? std::to_string(seconds / 60) + " min " : std::string()) + std::to_string(seconds % 60) + " s";
}

std::string percent_text(double share) {
	return std::to_string(std::max<std::int64_t>(std::llround(share * 100.0), 1)) + " %";
}

std::string spell_text(std::int64_t usec, bool is_least) {
	return (is_least ? "at least " : "") + number_text(static_cast<double>(usec) / 1e6, logic::ValueUnit::NONE, 2) + " s";
}

/// Writes the parts of the line.
class Line {
public:
	Line(const BudgetsTold &told, const std::vector<WatchColumn> &columns) : told_(told), columns_(columns) {
		for (const BudgetTold &one : told.budgets) {
			judged_usec_ = std::max(judged_usec_, one.measured_usec);
		}
	}

	std::string text() const { return text("budgets", not_measured()); }
	std::string text_of_run() const { return text("Budgets in this run", not_measured_counts()); }

private:
	std::string text(const char *begins, const std::string &not_measured) const {
		std::string text = begins + (" (" + time_text(judged_usec_)) + " judged): ";
		const std::size_t begin = text.size();
		const auto add = [&](const std::string &part) { text += part.empty() ? part : (text.size() == begin ? "" : ". ") + part; };
		add(group(Verdict::BROKEN, "broken", [this](const BudgetTold &one) {
			return name(one) + " worst " + value(one, one.worst) + " (budget " + value(one, one.budget) + own_time(one, ", judged for ") + ")";
		}));
		add(group(Verdict::IN_SPELLS, "over in short spells", [this](const BudgetTold &one) {
			return name(one) + (one.has_hidden ? " at least " : " ") + percent_text(one.over_share) + " of the time, longest " + spell_text(one.longest_usec, one.has_cut_row || one.has_hidden) + ", worst " + value(one, one.worst) + " (budget " + value(one, one.budget) + own_time(one, ", judged for ") + ")";
		}));
		add(held());
		add(held_with_noise());
		add(not_measured);
		if (told_.refused_share >= REFUSED_SHARE) {
			add("The game asked not to be judged for " + percent_text(told_.refused_share) + " of the time");
		}
		if (told_.left_out > 0) {
			add(std::to_string(told_.left_out) + " more got a budget later, and the watch has no room for them. Begin it again to judge them");
		}
		return text + ".";
	}

	const WatchColumn &column(const BudgetTold &one) const { return columns_[one.column]; }
	const std::string &name(const BudgetTold &one) const { return column(one).name; }
	std::string value(const BudgetTold &one, double number) const { return number_text(number, column(one).unit, column(one).precision); }

	/// Its name, with its budget where the figure had several.
	std::string label(const BudgetTold &one) const {
		const auto same = std::count_if(told_.budgets.begin(), told_.budgets.end(), [&one](const BudgetTold &other) { return other.column == one.column; });
		return same == 1 || std::isnan(one.budget) ? name(one) : name(one) + " at " + value(one, one.budget);
	}

	bool is_whole(const BudgetTold &one) const { return static_cast<double>(one.measured_usec) >= WHOLE_SHARE * static_cast<double>(judged_usec_); }
	std::string own_time(const BudgetTold &one, const char *words) const { return is_whole(one) ? std::string() : words + time_text(one.measured_usec); }

	template <typename Text>
	std::string group(Verdict verdict, const char *words, const Text &text_of) const {
		std::string parts;
		std::size_t count = 0;
		for (const BudgetTold &one : told_.budgets) {
			if (one.verdict == verdict) {
				parts += (count++ == 0 ? "" : ", ") + text_of(one);
			}
		}
		return count == 0 ? std::string() : std::to_string(count) + " " + words + ": " + parts;
	}

	/// The names of those that are held are not in it, but for those with a time or a budget of their own.
	std::string held() const {
		std::string parts;
		std::size_t count = 0;
		for (const BudgetTold &one : told_.budgets) {
			if (one.verdict != Verdict::HELD) {
				continue;
			}
			++count;
			if (const std::string own = label(one); !is_whole(one) || own != name(one)) {
				parts += (parts.empty() ? "" : ", ") + own + own_time(one, " only for ");
			}
		}
		return count == 0 ? std::string() : std::to_string(count) + " held" + (parts.empty() ? "" : " (" + parts + ")");
	}

	/// Nobody takes a figure that is held for one that was never over its budget.
	std::string held_with_noise() const {
		std::string parts;
		for (const BudgetTold &one : told_.budgets) {
			if (one.verdict == Verdict::HELD && !std::isnan(one.worst)) {
				const std::string time = one.over_usec == 0 ? "a moment" : spell_text(one.over_usec, one.has_cut_row || one.has_hidden) + " in all";
				parts += (parts.empty() ? "" : ", ") + name(one) + " over its budget for " + time + ", worst " + value(one, one.worst) + " (budget " + value(one, one.budget) + ")";
			}
		}
		return parts.empty() ? std::string() : "Held, but not all the time: " + parts;
	}

	/// Each reason once, after the names that have it.
	std::string not_measured() const {
		std::array<std::string, REASONS.size()> names;
		std::size_t count = 0;
		for (const BudgetTold &one : told_.budgets) {
			if (one.verdict == Verdict::NOT_MEASURED) {
				std::string &same = names[static_cast<std::size_t>(one.why)];
				same += (same.empty() ? "" : ", ") + label(one);
				++count;
			}
		}
		std::string parts;
		for (std::size_t why = 0; why < names.size(); ++why) {
			if (!names[why].empty()) {
				parts += (parts.empty() ? "" : "; ") + names[why] + " (" + REASONS[why] + ")";
			}
		}
		return count == 0 ? std::string() : std::to_string(count) + " not measured: " + parts;
	}

	std::string not_measured_counts() const {
		std::array<std::size_t, REASONS.size()> counts{};
		std::size_t all = 0;
		for (const BudgetTold &one : told_.budgets) {
			if (one.verdict == Verdict::NOT_MEASURED) {
				++counts[static_cast<std::size_t>(one.why)];
				++all;
			}
		}
		std::string parts;
		for (std::size_t why = 0; why < counts.size(); ++why) {
			if (counts[why] == all && all > 0) {
				return std::to_string(all) + " not measured (" + REASONS[why] + ")";
			}
			if (counts[why] > 0) {
				parts += (parts.empty() ? "" : ", ") + std::to_string(counts[why]) + " (" + REASONS[why] + ")";
			}
		}
		return all == 0 ? std::string() : std::to_string(all) + " not measured: " + parts;
	}

	const BudgetsTold &told_;
	const std::vector<WatchColumn> &columns_;
	std::int64_t judged_usec_ = 0;
};

} // namespace

const char *not_judged_text(NotJudged why) {
	return REASONS[static_cast<std::size_t>(why)];
}

std::string budgets_text(const BudgetsTold &told, const std::vector<WatchColumn> &columns) {
	return Line(told, columns).text();
}

std::string run_budgets_text(const BudgetsTold &told, const std::vector<WatchColumn> &columns) {
	return Line(told, columns).text_of_run();
}

} // namespace gubbins::remote
