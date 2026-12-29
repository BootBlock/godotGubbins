#include "modules/remote/logic/value_record.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <utility>

namespace gubbins::remote {

namespace {

/// The marks from this one on are the reasons for no value.
constexpr std::uint8_t NONE_MARK = static_cast<std::uint8_t>(Precision::WHOLE) + 1;

struct KindParts {
	std::size_t count;
	std::size_t ranged;
	std::array<const char *, MOST_PARTS> names;
};

const KindParts &parts_of(ValueKind kind) {
	static constexpr std::array<KindParts, 7> KINDS{ {
			{ MOST_PARTS, 0, { "", "", "", "", "" } },
			{ 1, 0, { "", "", "", "", "" } },
			{ 3, 2, { "x", "y", "length", "", "" } },
			{ 4, 3, { "x", "y", "z", "length", "" } },
			{ 5, 4, { "x", "y", "z", "w", "length" } },
			{ 4, MOST_PARTS, { "r", "g", "b", "a", "" } },
			{ 4, MOST_PARTS, { "x", "y", "z", "w", "" } },
	} };
	return KINDS[static_cast<std::size_t>(kind)];
}

bool is_same(double one, double other) {
	return one == other || (std::isnan(one) && std::isnan(other));
}

/// Whether `number` is `limit` as a 32-bit value has it: the engine keeps most numbers so, and 0.9 is then a little less.
/// A length comes from several such numbers, so it may differ by a few of their last places.
bool is_at_limit(double number, double limit, bool is_length) {
	if (is_length) {
		constexpr double LAST_PLACES = 4.0 * std::numeric_limits<float>::epsilon();
		return std::abs(number - limit) <= LAST_PLACES * std::abs(limit);
	}
	return limit != std::trunc(limit) && std::abs(limit) <= std::numeric_limits<float>::max() && number == static_cast<double>(static_cast<float>(limit));
}

/// How far `number` is outside, or 0. NaN is as far as infinity.
double distance_outside(double number, const WatchedValue &value, bool is_length) {
	if (!std::isfinite(number)) {
		return std::numeric_limits<double>::infinity();
	}
	if ((std::isfinite(value.least) && is_at_limit(number, value.least, is_length)) || (std::isfinite(value.most) && is_at_limit(number, value.most, is_length))) {
		return 0.0;
	}
	return std::max({ value.least - number, number - value.most, 0.0 });
}

/// "231 to 234 (worst 460), 300", and how many stretches are left out.
std::string stretches_text(const Stretches &stretches, bool has_worst) {
	std::string text;
	for (const Stretches::Stretch &one : stretches.first_ones) {
		text += (text.empty() ? "" : ", ") + std::to_string(one.first);
		if (one.last > one.first) {
			text += " to " + std::to_string(one.last);
		}
		if (has_worst) {
			text += (one.last > one.first ? " (worst " : " (") + figure_text(one.worst) + ")";
		}
	}
	if (const std::int64_t more = stretches.count - static_cast<std::int64_t>(stretches.first_ones.size()); more > 0) {
		text += ", and " + std::to_string(more) + " more times";
	}
	return text;
}

void add_part(logic::TextEntries &text, const char *name, const PartFigures &part, std::int64_t steps, bool has_range) {
	const std::string lead = std::string("\n  ") + name + (*name == '\0' ? "" : ": ");
	if (part.counted == 0) {
		text.add(lead + "never a finite number");
	} else if (part.smallest == part.largest) {
		text.add(lead + "always " + figure_text(part.smallest));
	} else {
		text.add(lead + "smallest " + figure_text(part.smallest) + " (step " + std::to_string(part.smallest_step) + "), largest " +
				figure_text(part.largest) + " (step " + std::to_string(part.largest_step) + "), mean " + figure_text(part.mean));
	}
	if (part.outside.steps > 0) {
		text.add("\n    OUT OF RANGE in " + std::to_string(part.outside.steps) + " of " + steps_text(steps) + ": " + stretches_text(part.outside, true));
	} else if (has_range) {
		text.add("\n    never out of range");
	}
	if (part.not_finite.steps > 0) {
		text.add("\n    not a number or infinite in " + steps_text(part.not_finite.steps) + ": " + stretches_text(part.not_finite, true));
	}
}

std::string range_text(const WatchedValue &value) {
	if (std::isinf(value.least)) {
		return "at most " + figure_text(value.most);
	}
	return std::isinf(value.most) ? "at least " + figure_text(value.least) : figure_text(value.least) + " to " + figure_text(value.most);
}

} // namespace

std::uint8_t mark_of(const Reading &reading) {
	const auto precision = static_cast<std::uint8_t>(reading.precision);
	return reading.kind == ValueKind::NONE ? static_cast<std::uint8_t>(NONE_MARK + static_cast<std::uint8_t>(reading.why_none)) : precision;
}

Reading marked(std::uint8_t mark, ValueKind kind) {
	Reading reading;
	if (mark >= NONE_MARK) {
		reading.why_none = static_cast<NoValue>(mark - NONE_MARK);
	} else {
		reading.kind = kind;
		reading.precision = static_cast<Precision>(mark);
	}
	return reading;
}

std::size_t part_count(ValueKind kind) {
	return parts_of(kind).count;
}

const char *part_name(ValueKind kind, std::size_t part) {
	return parts_of(kind).names[part];
}

std::size_t ranged_part(ValueKind kind) {
	return parts_of(kind).ranged;
}

void Stretches::add(std::int64_t step, double value, double distance) {
	++steps;
	const bool goes_on = count > 0 && step == last_step_ + 1;
	last_step_ = step;
	if (!goes_on) {
		if (++count <= static_cast<std::int64_t>(MOST)) {
			first_ones.push_back({ step, step, value, distance });
		}
		return;
	}
	if (count <= static_cast<std::int64_t>(MOST)) {
		Stretch &open = first_ones.back();
		open.last = step;
		if (distance > open.distance) {
			open.worst = value;
			open.distance = distance;
		}
	}
}

bool ValueFigures::is_outside() const {
	return std::any_of(parts.begin(), parts.end(), [](const PartFigures &part) { return part.outside.steps > 0; });
}

bool ValueFigures::is_not_finite() const {
	return std::any_of(parts.begin(), parts.end(), [](const PartFigures &part) { return part.not_finite.steps > 0; });
}

ValueRecord::ValueRecord(std::vector<WatchedValue> values, std::int64_t steps, std::size_t most_numbers) : wanted_steps_(steps) {
	figures_.resize(values.size());
	for (std::size_t index = 0; index < values.size(); ++index) {
		offsets_.push_back(width_);
		width_ += part_count(values[index].kind);
		ValueFigures &figures = figures_[index];
		figures.value = std::move(values[index]);
		// A step of the game then takes no memory, except for the text of a rare case.
		figures.no_node.first_ones.reserve(Stretches::MOST);
		figures.no_value.first_ones.reserve(Stretches::MOST);
		figures.replaced.reserve(Stretches::MOST);
		for (PartFigures &part : figures.parts) {
			part.not_finite.first_ones.reserve(Stretches::MOST);
			part.outside.first_ones.reserve(Stretches::MOST);
		}
	}
	const std::size_t fitting = most_numbers / std::max<std::size_t>(width_, 1);
	rows_ = std::max<std::int64_t>(1, std::min(steps, static_cast<std::int64_t>(fitting)));
	const auto rows = static_cast<std::size_t>(rows_);
	numbers_.resize(rows * width_);
	marks_.resize(rows * figures_.size());
	frames_.resize(rows);
}

void ValueRecord::begin_step(std::int64_t physics_frame) {
	++step_;
	if (step_ == 1) {
		first_frame_ = physics_frame;
	}
	last_frame_ = physics_frame;
	const std::size_t row = row_of(step_);
	frames_[row] = physics_frame;
	std::fill_n(marks_.begin() + static_cast<std::ptrdiff_t>(row * figures_.size()), figures_.size(), mark_of({}));
}

void ValueRecord::set(std::size_t value, const Reading &reading) {
	const ValueKind kind = reading.kind;
	ValueFigures &figures = figures_[value];
	if (figures.value.kind == ValueKind::NONE) {
		figures.value.kind = kind;
	}
	if (figures.value.kind != kind) {
		set_missing(value, NoValue::OTHER_TYPE);
		return;
	}
	const std::size_t row = row_of(step_);
	marks_[row * figures_.size() + value] = mark_of(reading);
	const std::size_t count = part_count(kind);
	std::uint64_t *bits = &numbers_[row * width_ + offsets_[value]];
	std::transform(reading.parts.begin(), reading.parts.begin() + static_cast<std::ptrdiff_t>(count), bits, [](double number) { return std::bit_cast<std::uint64_t>(number); });
	if (reading.precision == Precision::WHOLE) {
		*bits = static_cast<std::uint64_t>(reading.whole);
	}
	for (std::size_t index = 0; index < count; ++index) {
		const double number = reading.parts[index];
		PartFigures &part = figures.parts[index];
		if (std::isfinite(number)) {
			if (number < part.smallest) {
				part.smallest = number;
				part.smallest_step = step_;
			}
			if (number > part.largest) {
				part.largest = number;
				part.largest_step = step_;
			}
			++part.counted;
			part.mean += (number - part.mean) / static_cast<double>(part.counted);
		} else {
			part.not_finite.add(step_, number);
		}
		const bool has_range = figures.value.has_range && index == ranged_part(kind);
		if (const double distance = has_range ? distance_outside(number, figures.value, kind != ValueKind::NUMBER) : 0.0; distance > 0.0) {
			part.outside.add(step_, number, distance);
		}
	}
}

void ValueRecord::set_rate(std::int64_t ticks) {
	if (rates_.empty() || rates_.back().ticks != ticks) {
		rates_.push_back({ step_, ticks });
	}
}

void ValueRecord::set_missing(std::size_t value, NoValue why) {
	Reading none;
	none.why_none = why;
	marks_[row_of(step_) * figures_.size() + value] = mark_of(none);
	(why == NoValue::NO_NODE ? figures_[value].no_node : figures_[value].no_value).add(step_);
}

void ValueRecord::set_replaced(std::size_t value) {
	ValueFigures &figures = figures_[value];
	if (++figures.replaced_count <= static_cast<std::int64_t>(Stretches::MOST)) {
		figures.replaced.push_back(step_);
	}
}

void ValueRecord::look_between(std::size_t value, const Reading &now) {
	const Reading last = step_ == 0 ? Reading() : reading(step_, value);
	if (last.kind == ValueKind::NONE || last.kind != now.kind) {
		return;
	}
	if (last.whole != now.whole || !std::equal(last.parts.begin(), last.parts.begin() + static_cast<std::ptrdiff_t>(part_count(now.kind)), now.parts.begin(), &is_same)) {
		++figures_[value].changed_between;
	}
}

Reading ValueRecord::reading(std::int64_t step, std::size_t value) const {
	const std::size_t row = row_of(step);
	Reading reading = marked(marks_[row * figures_.size() + value], figures_[value].value.kind);
	if (reading.kind == ValueKind::NONE) {
		return reading;
	}
	const std::uint64_t *bits = &numbers_[row * width_ + offsets_[value]];
	if (reading.precision == Precision::WHOLE) {
		reading.whole = static_cast<std::int64_t>(*bits);
		reading.parts[0] = static_cast<double>(reading.whole);
	} else {
		std::transform(bits, bits + part_count(reading.kind), reading.parts.begin(), [](std::uint64_t number) { return std::bit_cast<double>(number); });
	}
	return reading;
}

std::int64_t ValueRecord::dropped() const {
	return std::max<std::int64_t>(0, step_ - rows_);
}

ValueRecord::Lines ValueRecord::lines(std::int64_t from, std::int64_t to, std::int64_t most) const {
	Lines lines;
	lines.first = std::max(from, dropped() + 1);
	for (const ValueFigures &figures : figures_) {
		lines.values.push_back(figures.value);
	}
	const std::int64_t last = std::min({ to, step_, lines.first + most - 1 });
	for (std::int64_t step = lines.first; step <= last; ++step) {
		lines.frames.push_back(frames_[row_of(step)]);
		for (std::size_t value = 0; value < figures_.size(); ++value) {
			lines.readings.push_back(reading(step, value));
		}
	}
	return lines;
}

std::string figure_text(double number, int digits) {
	if (std::isnan(number)) {
		return "not a number";
	}
	if (std::isinf(number)) {
		return number > 0.0 ? "infinite" : "minus infinite";
	}
	constexpr double MOST_EXACT = 9007199254740992.0;
	if (std::abs(number) <= MOST_EXACT && number == std::trunc(number)) {
		return std::to_string(static_cast<std::int64_t>(number));
	}
	std::array<char, 32> text{};
	const int length = std::snprintf(text.data(), text.size(), "%.*g", digits, number);
	return { text.data(), static_cast<std::size_t>(std::max(length, 0)) };
}

std::string steps_text(std::int64_t count) {
	return std::to_string(count) + (count == 1 ? " step" : " steps");
}

std::string reading_text(const Reading &reading, int digits) {
	if (reading.kind == ValueKind::NONE) {
		return "-";
	}
	if (reading.precision == Precision::WHOLE) {
		return std::to_string(reading.whole);
	}
	std::string text;
	for (std::size_t part = 0; part < part_count(reading.kind); ++part) {
		text += (part == 0 ? "" : ", ") + figure_text(reading.parts[part], digits);
	}
	return text;
}

logic::TextEntries figures_text(const std::vector<ValueFigures> &values, std::int64_t steps, const std::vector<std::string> &now_at) {
	logic::TextEntries text;
	for (std::size_t index = 0; index < values.size(); ++index) {
		const ValueFigures &figures = values[index];
		const WatchedValue &value = figures.value;
		text.add((index == 0 ? "" : "\n") + value.path + " " + value.property + (value.has_range ? ", range " + range_text(value) : ""));
		const std::size_t ranged = ranged_part(value.kind);
		if (value.kind == ValueKind::NONE) {
			text.add("\n  no value came");
		} else {
			for (std::size_t part = 0; part < part_count(value.kind); ++part) {
				add_part(text, part_name(value.kind, part), figures.parts[part], steps, value.has_range && part == ranged);
			}
		}
		if (value.has_range && ranged == MOST_PARTS) {
			text.add("\n  the range had no effect: name one part, such as " + value.property + ":" + part_name(value.kind, 0));
		}
		if (figures.changed_between > 0) {
			text.add("\n  also changes between the steps, after " + std::to_string(figures.changed_between) + " of them");
		}
		if (figures.no_node.steps > 0) {
			text.add("\n  no node in " + steps_text(figures.no_node.steps) + ": " + stretches_text(figures.no_node, false));
		}
		if (figures.no_value.steps > 0) {
			text.add("\n  no such property, or of another type, in " + steps_text(figures.no_value.steps) + ": " + stretches_text(figures.no_value, false));
		}
		if (figures.replaced_count > 0) {
			std::string from;
			for (const std::int64_t step : figures.replaced) {
				from += (from.empty() ? "" : ", ") + std::to_string(step);
			}
			if (const std::int64_t more = figures.replaced_count - static_cast<std::int64_t>(figures.replaced.size()); more > 0) {
				from += ", and " + std::to_string(more) + " more times";
			}
			text.add("\n  another node with this path from step " + from);
		}
		if (index < now_at.size() && !now_at[index].empty()) {
			text.add("\n  the node is now " + now_at[index]);
		}
	}
	return text;
}

logic::TextEntries lines_text(const ValueRecord::Lines &lines) {
	logic::TextEntries text;
	std::string head = "step, physics frame";
	for (const WatchedValue &value : lines.values) {
		head += " | " + value.path + " " + value.property;
		for (std::size_t part = 0; value.kind > ValueKind::NUMBER && part < part_count(value.kind); ++part) {
			head += std::string(part == 0 ? ": " : ", ") + part_name(value.kind, part);
		}
	}
	text.add(head);
	for (std::size_t row = 0; row < lines.frames.size(); ++row) {
		std::string line = "\n" + std::to_string(lines.first + static_cast<std::int64_t>(row)) + ", " + std::to_string(lines.frames[row]);
		for (std::size_t value = 0; value < lines.values.size(); ++value) {
			line += " | " + reading_text(lines.readings[row * lines.values.size() + value]);
		}
		text.add(line);
	}
	return text;
}

} // namespace gubbins::remote
