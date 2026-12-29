#include "pitwall/run_comparison.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <string_view>

namespace gubbins::pitwall {

namespace {

using remote::NoValue;
using remote::Precision;
using remote::Reading;
using remote::RecordedRun;
using remote::steps_text;
using remote::ValueKind;

/// The numbers that a value is made of. A length only follows from them.
std::size_t own_parts(ValueKind kind) {
	const std::size_t count = remote::part_count(kind);
	return std::string_view(remote::part_name(kind, count - 1)) == "length" ? count - 1 : count;
}

/// How far two readings are apart, and in which part. 0 for equal ones, and infinite where no number says it.
struct Distance {
	double size = 0.0;
	std::size_t part = 0;
};

Distance distance_of(const Reading &one, const Reading &other) {
	constexpr double INFINITE = std::numeric_limits<double>::infinity();
	if (one.kind != other.kind || (one.kind == ValueKind::NONE && one.why_none != other.why_none)) {
		return { INFINITE };
	}
	Distance distance;
	if (one.kind == ValueKind::NONE) {
		return distance;
	}
	if (one.precision == Precision::WHOLE && other.precision == Precision::WHOLE) {
		// Two large ones may be the same `double`.
		return { one.whole == other.whole ? 0.0 : std::max(1.0, std::abs(one.parts[0] - other.parts[0])) };
	}
	for (std::size_t part = 0; part < own_parts(one.kind); ++part) {
		const double a = one.parts[part];
		const double b = other.parts[part];
		if (a == b || (std::isnan(a) && std::isnan(b))) {
			continue;
		}
		const double apart = std::isfinite(a) && std::isfinite(b) ? std::abs(a - b) : INFINITE;
		if (apart > distance.size) {
			distance = { apart, part };
		}
	}
	return distance;
}

bool is_exact(const Reading &one, const Reading &other) {
	return one.precision != Precision::MEASURED && other.precision != Precision::MEASURED;
}

std::string name_of(const RecordedRun::Value &value) {
	return value.path + " " + value.property;
}

std::string names_of(const RecordedRun &run) {
	std::string names;
	for (const RecordedRun::Value &value : run.values) {
		names += (names.empty() ? "" : ", ") + name_of(value);
	}
	return names;
}

/// The place of the value of the same name in `run`, or the number of its values.
std::size_t place_in(const RecordedRun &run, const RecordedRun::Value &value) {
	const auto found = std::find_if(run.values.begin(), run.values.end(), [&value](const RecordedRun::Value &one) { return name_of(one) == name_of(value); });
	return static_cast<std::size_t>(std::distance(run.values.begin(), found));
}

bool has_all_of(const RecordedRun &run, const RecordedRun &other) {
	return std::all_of(other.values.begin(), other.values.end(), [&run](const RecordedRun::Value &value) { return place_in(run, value) < run.values.size(); });
}

/// The first step up to `last` in which the runs got other inputs, or 0.
std::int64_t other_input_at(const RecordedRun &one, const RecordedRun &other, std::int64_t last) {
	const auto step_of = [last](const RecordedRun &run, std::size_t index) {
		return index < run.inputs.size() && run.inputs[index].step <= last ? run.inputs[index].step : std::numeric_limits<std::int64_t>::max();
	};
	for (std::size_t index = 0;; ++index) {
		const std::int64_t step = std::min(step_of(one, index), step_of(other, index));
		if (step > last) {
			return 0;
		}
		if (step_of(one, index) != step_of(other, index) || one.inputs[index].what != other.inputs[index].what) {
			return step;
		}
	}
}

/// The physics steps a second in `step`.
std::int64_t rate_at(const RecordedRun &run, std::int64_t step) {
	const auto after = std::find_if(run.rates.begin(), run.rates.end(), [step](const remote::ValueRecord::Rate &rate) { return rate.step > step; });
	return after == run.rates.begin() ? 0 : std::prev(after)->ticks;
}

/// The first step up to `last` with another number of physics steps a second, or 0.
std::int64_t other_rate_at(const RecordedRun &one, const RecordedRun &other, std::int64_t last) {
	std::int64_t first = 0;
	for (const RecordedRun *run : { &one, &other }) {
		for (const remote::ValueRecord::Rate &rate : run->rates) {
			if (rate.step <= last && (first == 0 || rate.step < first) && rate_at(one, rate.step) != rate_at(other, rate.step)) {
				first = rate.step;
			}
		}
	}
	return first;
}

ValueComparison compared(const RecordedRun &one, const RecordedRun &other, std::size_t in_one, std::int64_t from, std::int64_t to, double tolerance) {
	ValueComparison value;
	value.in_one = in_one;
	value.in_other = place_in(other, one.values[in_one]);
	for (std::int64_t step = from; step <= to; ++step) {
		const Reading &a = one.reading(step, in_one);
		const Reading &b = other.reading(step, value.in_other);
		const double size = distance_of(a, b).size;
		if (size == 0.0) {
			value.not_known += a.kind == ValueKind::NONE && a.why_none == NoValue::OTHER_TYPE ? 1 : 0;
			continue;
		}
		if (size > tolerance || is_exact(a, b)) {
			value.differs_at = step;
			break;
		}
		if (size > value.nearly) {
			value.nearly = size;
			value.nearly_at = step;
		}
	}
	return value;
}

std::string value_text(const Reading &reading, int digits) {
	if (reading.kind == ValueKind::NONE) {
		return reading.why_none == NoValue::NO_NODE ? "no node" : "no such value";
	}
	return remote::reading_text(reading, digits);
}

/// "231: 60 | 61.5", with all digits where the usual ones do not show the difference.
std::string step_text(const Reading &one, const Reading &other, std::int64_t step) {
	constexpr int USUAL_DIGITS = 7;
	constexpr int ALL_DIGITS = 17;
	std::string a = value_text(one, USUAL_DIGITS);
	std::string b = value_text(other, USUAL_DIGITS);
	if (a == b && distance_of(one, other).size > 0.0) {
		a = value_text(one, ALL_DIGITS);
		b = value_text(other, ALL_DIGITS);
	}
	return "\n    " + std::to_string(step) + ": " + a + " | " + b;
}

std::string nearly_text(const ValueComparison &value) {
	return remote::figure_text(value.nearly) + " (step " + std::to_string(value.nearly_at) + ")";
}

std::string part_list(ValueKind kind) {
	std::string names;
	for (std::size_t part = 0; kind > ValueKind::NUMBER && part < remote::part_count(kind); ++part) {
		names += (part == 0 ? ": " : ", ") + std::string(remote::part_name(kind, part));
	}
	return names;
}

std::string different_text(const ValueComparison &value, const RunComparison &found, const RecordedRun &one, const RecordedRun &other) {
	const RecordedRun::Value &named = one.values[value.in_one];
	const Reading &a = one.reading(value.differs_at, value.in_one);
	const Reading &b = other.reading(value.differs_at, value.in_other);
	std::string text = "\n  " + name_of(named) + part_list(named.kind == ValueKind::NONE ? other.values[value.in_other].kind : named.kind);
	if (value.differs_at > found.from) {
		text += step_text(one.reading(value.differs_at - 1, value.in_one), other.reading(value.differs_at - 1, value.in_other), value.differs_at - 1);
	}
	text += step_text(a, b, value.differs_at);
	if (const Distance distance = distance_of(a, b); std::isfinite(distance.size) && !is_exact(a, b)) {
		const std::string part = remote::part_name(a.kind, distance.part);
		text += "  (" + (part.empty() ? part : part + " ") + "differs by " + remote::figure_text(distance.size) + ")";
	}
	if (value.nearly > 0.0) {
		text += "\n    before that inside the tolerance, by at most " + nearly_text(value);
	}
	return text;
}

} // namespace

std::int64_t RunComparison::count_at(std::int64_t step) const {
	return std::count_if(values.begin(), values.end(), [step](const ValueComparison &value) { return value.differs_at == step; });
}

RunComparison compare_runs(const NamedRun &one, const NamedRun &other, double tolerance) {
	const RecordedRun &a = one.run;
	const RecordedRun &b = other.run;
	RunComparison found;
	if (!has_all_of(a, b) || !has_all_of(b, a)) {
		found.problem = "The two records have other values. " + one.id + ": " + names_of(a) + ". " + other.id + ": " + names_of(b) + ". Record the same `values` in both games.";
		return found;
	}
	found.from = std::max(a.first, b.first);
	found.to = std::min(a.steps, b.steps);
	if (found.from > found.to) {
		const auto range = [](const NamedRun &named) {
			return named.id + (named.run.steps < named.run.first ? std::string(" has none") : " has the steps " + std::to_string(named.run.first) + " to " + std::to_string(named.run.steps));
		};
		found.problem = "The two records have no step in common: " + range(one) + ", and " + range(other) + ".";
		return found;
	}
	if (const std::int64_t step = other_rate_at(a, b, found.to); step > 0) {
		found.problem = "In step " + std::to_string(step) + ", " + one.id + " has " + std::to_string(rate_at(a, step)) + " physics steps a second and " + other.id + " has " +
				std::to_string(rate_at(b, step)) + ", so equal steps are not of the same time.";
		return found;
	}
	found.other_input_at = other_input_at(a, b, found.to);
	for (std::size_t value = 0; value < a.values.size(); ++value) {
		// The same value twice is one value.
		if (place_in(a, a.values[value]) == value) {
			found.values.push_back(compared(a, b, value, found.from, found.to, tolerance));
		}
	}
	std::stable_sort(found.values.begin(), found.values.end(), [](const ValueComparison &x, const ValueComparison &y) {
		const auto order = [](std::int64_t step) { return step == 0 ? std::numeric_limits<std::int64_t>::max() : step; };
		return order(x.differs_at) < order(y.differs_at);
	});
	return found;
}

std::string comparison_head(const RunComparison &found, const NamedRun &one, const NamedRun &other, double tolerance) {
	const std::int64_t at = found.differs_at();
	const bool is_exactly_same = at == 0 && std::all_of(found.values.begin(), found.values.end(), [](const ValueComparison &value) { return value.nearly == 0.0; });
	const bool knows_all = std::all_of(found.values.begin(), found.values.end(), [](const ValueComparison &value) { return value.not_known == 0; });
	const std::string allowed = "the tolerance of " + remote::figure_text(tolerance);
	std::string head = one.id + " and " + other.id + ": ";
	if (at == 0) {
		head += (!knows_all ? "no difference found in " : is_exactly_same ? "exactly the same in all " : "the same within " + allowed + " in all ") + steps_text(found.to - found.from + 1) + " that both have.";
	} else {
		head += "the first difference is at step " + std::to_string(at) + ", in " + std::to_string(found.count_at(at)) + " of " + std::to_string(found.values.size()) +
				(found.values.size() == 1 ? " value" : " values") + ", with " + allowed + ".";
	}
	if (one.run.steps != other.run.steps) {
		head += " " + one.id + " has " + steps_text(one.run.steps) + " and " + other.id + " has " + std::to_string(other.run.steps) + ". This compares the steps to " + std::to_string(found.to) + ".";
	}
	if (found.from > 1) {
		head += " It leaves out the steps before " + std::to_string(found.from) + ", because a record keeps 500,000 numbers.";
	}
	if (found.other_input_at > 0) {
		head += " From step " + std::to_string(found.other_input_at) + ", the runs got other inputs from `input`, so they are not two equal runs.";
	}
	head += " Pitwall does not compare what a user pressed.";
	if (at == 0) {
		return head;
	}
	if (at == 1) {
		head += " Either the runs did not begin equal (start both games with `paused`), or the change works at once.";
		if (one.run.first_frame != other.run.first_frame) {
			head += " Step 1 was physics frame " + std::to_string(one.run.first_frame) + " in " + one.id + " and " + std::to_string(other.run.first_frame) + " in " + other.id + ".";
		}
	} else if (at == found.from) {
		head += " The runs may differ since an earlier step.";
	}
	return head + " It proves nothing unless two runs of the unchanged game are the same up to this step.";
}

std::string comparison_body(const RunComparison &found, const NamedRun &one, const NamedRun &other) {
	std::string text;
	std::int64_t title_of = -1;
	const std::int64_t first = found.differs_at();
	for (const ValueComparison &value : found.values) {
		const std::int64_t title = value.differs_at == 0 || value.differs_at == first ? value.differs_at : first + 1;
		if (title != title_of) {
			title_of = title;
			text += text.empty() ? "" : "\n";
			if (value.differs_at == 0) {
				text += "The same in these steps:";
			} else if (value.differs_at > first) {
				text += "Differ later:";
			} else {
				text += found.count_at(first) == 1 ? "Differs first (step: " : "Differ first, all in the same step (step: ";
				text += one.id + " | " + other.id + "):";
			}
		}
		if (value.differs_at > 0) {
			text += different_text(value, found, one.run, other.run);
			continue;
		}
		text += "\n  " + name_of(one.run.values[value.in_one]) + ": ";
		const bool never_came = one.run.values[value.in_one].kind == ValueKind::NONE && other.run.values[value.in_other].kind == ValueKind::NONE;
		text += never_came ? "no value came in either" : value.nearly == 0.0 ? "exactly" : "not exactly, the largest difference is " + nearly_text(value);
		text += value.not_known == 0 ? "" : ". Not known for " + steps_text(value.not_known) + ", because it was no number or of another type in both";
	}
	return text;
}

} // namespace gubbins::pitwall
