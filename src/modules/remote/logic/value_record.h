#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "core/logic/redactor.h"

namespace gubbins::remote {

/// What a watched value is, which says into how many numbers it goes.
enum class ValueKind : std::uint8_t {
	NONE, ///< Not seen yet.
	NUMBER, ///< Also yes (1) and no (0).
	VECTOR2,
	VECTOR3,
	VECTOR4,
	COLOUR,
	QUATERNION,
};

/// The most numbers of one value: four parts and a length.
inline constexpr std::size_t MOST_PARTS = 5;
/// The numbers of one value, in the order of `part_name`.
using ValueParts = std::array<double, MOST_PARTS>;

/// How exactly two values of a kind can be compared.
enum class Precision : std::uint8_t {
	MEASURED, ///< A number with a fraction, which may be a little off.
	EXACT, ///< Yes or no, or a vector of whole numbers.
	WHOLE, ///< One whole number. `Reading::whole` has all its digits.
};

/// Why a step has no value.
enum class NoValue : std::uint8_t {
	NO_NODE,
	OTHER_TYPE, ///< The property is gone, or is no number any more.
};

/// A value at one moment.
struct Reading {
	/// `NONE`: there is no value.
	ValueKind kind = ValueKind::NONE;
	ValueParts parts{};
	Precision precision = Precision::MEASURED;
	std::int64_t whole = 0;
	/// Only for the kind `NONE`.
	NoValue why_none = NoValue::NO_NODE;
};

/// A `Reading` as one byte, without its numbers: its precision, or why there is none.
std::uint8_t mark_of(const Reading &reading);
/// The reading of `mark` for a value of `kind`, still without its numbers. Its kind is `NONE` where there are none.
Reading marked(std::uint8_t mark, ValueKind kind);

/// How many numbers a value of `kind` has. One that was not seen yet may need the most.
std::size_t part_count(ValueKind kind);
/// "x", "length", or empty for a plain number.
const char *part_name(ValueKind kind, std::size_t part);
/// The part that a range of the whole value applies to, or `MOST_PARTS` where it needs one part by name.
std::size_t ranged_part(ValueKind kind);

/// Up to `MOST` stretches of steps that follow each other. It counts all of them.
struct Stretches {
	static constexpr std::size_t MOST = 8;
	struct Stretch {
		std::int64_t first = 0;
		std::int64_t last = 0;
		/// The value that is farthest outside the range, and how far.
		double worst = 0.0;
		double distance = 0.0;
	};

	void add(std::int64_t step, double value = 0.0, double distance = 0.0);

	std::vector<Stretch> first_ones;
	std::int64_t count = 0;
	std::int64_t steps = 0;

private:
	std::int64_t last_step_ = -1;
};

/// What an agent wants of one value.
struct WatchedValue {
	/// As the agent wrote them.
	std::string path;
	std::string property;
	double least = -std::numeric_limits<double>::infinity();
	double most = std::numeric_limits<double>::infinity();
	bool has_range = false;
	/// What it is now, or `NONE` for a node that is not there yet.
	ValueKind kind = ValueKind::NONE;
};

/// The figures of one number, over every step.
struct PartFigures {
	double smallest = std::numeric_limits<double>::infinity();
	double largest = -std::numeric_limits<double>::infinity();
	double mean = 0.0;
	std::int64_t smallest_step = 0;
	std::int64_t largest_step = 0;
	/// The steps that count in the three above.
	std::int64_t counted = 0;
	/// NaN and infinity.
	Stretches not_finite;
	Stretches outside;
};

/// All that is said of one value.
struct ValueFigures {
	WatchedValue value;
	std::array<PartFigures, MOST_PARTS> parts;
	Stretches no_node;
	Stretches no_value;
	/// After how many steps it had another value as the next step began.
	std::int64_t changed_between = 0;
	/// The first steps with another node than before, and how many there were.
	std::vector<std::int64_t> replaced;
	std::int64_t replaced_count = 0;

	bool is_outside() const;
	/// It was NaN or infinite in some step.
	bool is_not_finite() const;
};

/// Values of a game over a number of steps. It takes its memory once, for the lines of the newest steps. The figures
/// cover every step.
class ValueRecord {
public:
	static constexpr std::size_t MOST_NUMBERS = 500'000;

	ValueRecord(std::vector<WatchedValue> values, std::int64_t steps, std::size_t most_numbers = MOST_NUMBERS);

	/// Begins the next step. Each value then gets one of the three below, and none twice.
	void begin_step(std::int64_t physics_frame);
	void set(std::size_t value, const Reading &reading);
	void set_missing(std::size_t value, NoValue why);
	/// The value comes from another node than before, from this step on.
	void set_replaced(std::size_t value);
	/// What the value is as the step after the last one begins.
	void look_between(std::size_t value, const Reading &reading);
	/// The physics steps a second in the step that runs.
	void set_rate(std::int64_t ticks);
	/// An input of `input` reaches the game in the step that runs or comes next. Two equal inputs have the same `what`.
	void add_input(std::uint64_t what) { inputs_.push_back({ step_ + 1, what }); }

	std::int64_t steps() const { return step_; }
	std::int64_t wanted_steps() const { return wanted_steps_; }
	bool is_full() const { return step_ >= wanted_steps_; }
	/// The steps whose lines are gone.
	std::int64_t dropped() const;
	std::int64_t first_frame() const { return first_frame_; }
	std::int64_t last_frame() const { return last_frame_; }
	const std::vector<ValueFigures> &figures() const { return figures_; }
	struct Input {
		std::int64_t step = 0;
		std::uint64_t what = 0;
	};
	const std::vector<Input> &inputs() const { return inputs_; }
	/// The physics steps a second from `step` on.
	struct Rate {
		std::int64_t step = 0;
		std::int64_t ticks = 0;
	};
	const std::vector<Rate> &rates() const { return rates_; }
	/// The value in a step whose line is left.
	Reading reading(std::int64_t step, std::size_t value) const;

	/// The lines of some steps, as plain values.
	struct Lines {
		std::int64_t first = 1;
		/// The numbers of each value, `NONE` for one that never came.
		std::vector<WatchedValue> values;
		std::vector<std::int64_t> frames;
		/// For each step, each value.
		std::vector<Reading> readings;
	};
	/// The steps `from` to `to` of those that are left, at most `most`.
	Lines lines(std::int64_t from, std::int64_t to, std::int64_t most) const;

private:
	std::size_t row_of(std::int64_t step) const { return static_cast<std::size_t>((step - 1) % rows_); }

	std::vector<ValueFigures> figures_;
	/// Where the numbers of each value begin in a row, and how many a row has.
	std::vector<std::size_t> offsets_;
	std::size_t width_ = 0;
	std::int64_t rows_ = 1;
	std::int64_t wanted_steps_ = 0;
	std::int64_t step_ = 0;
	std::int64_t first_frame_ = 0;
	std::int64_t last_frame_ = 0;
	/// The bits of each number: a `double`, or the whole number where the mark says `WHOLE`.
	std::vector<std::uint64_t> numbers_;
	/// The `Precision` of each value, or one of the marks for no value.
	std::vector<std::uint8_t> marks_;
	std::vector<Input> inputs_;
	std::vector<Rate> rates_;
	std::vector<std::int64_t> frames_;
};

/// `number` for a reader: a whole number in full, else `digits` digits. "not a number" and "infinite" in words.
std::string figure_text(double number, int digits = 7);
/// "1 step", "2 steps".
std::string steps_text(std::int64_t count);
/// The numbers of `reading` with a comma between them, or "-" for no value. `digits` is for those with a fraction.
std::string reading_text(const Reading &reading, int digits = 7);
/// The figures of `values`, a few lines for each. `now_at` has the new path of a node that moved, or an empty text.
logic::TextEntries figures_text(const std::vector<ValueFigures> &values, std::int64_t steps, const std::vector<std::string> &now_at);
/// One line for each step, below a line that names the values.
logic::TextEntries lines_text(const ValueRecord::Lines &lines);

} // namespace gubbins::remote
