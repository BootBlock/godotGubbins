// Pins the record of values over time. The regressions each catches: a step outside the range that has another number or is
// lost, a mean that NaN spoils, figures that forget the steps whose lines are gone, a missing step that counts as a value,
// and a note of `_process` that reads like a fault.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "modules/remote/logic/value_record.h"

using namespace gubbins::remote;

namespace {

constexpr double NAN_NUMBER = std::numeric_limits<double>::quiet_NaN();
constexpr double INFINITE = std::numeric_limits<double>::infinity();

WatchedValue number(double least = -INFINITE, double most = INFINITE) {
	return { "Boat", "speed", least, most, std::isfinite(least) || std::isfinite(most), ValueKind::NUMBER };
}

void add(ValueRecord &record, double value) {
	record.begin_step(100 + record.steps());
	record.set(0, { ValueKind::NUMBER, { value } });
}

std::string text_of(const ValueRecord &record) {
	return figures_text(record.figures(), record.steps(), {}).text;
}

} // namespace

TEST_CASE("a record names exactly the steps outside the range") {
	ValueRecord record({ number(0.0, 5.0) }, 10);
	for (const double value : { 0.0, 5.0, 6.0, 9.0, 7.0, 5.0, -1.0, 1.0 }) {
		add(record, value);
	}
	CHECK(text_of(record) == "Boat speed, range 0 to 5\n  smallest -1 (step 7), largest 9 (step 4), mean 4\n"
							 "    OUT OF RANGE in 4 of 8 steps: 3 to 5 (worst 9), 7 (-1)");
	CHECK(record.first_frame() == 100);
	CHECK(record.last_frame() == 107);
	CHECK_FALSE(record.is_full());
}

TEST_CASE("a 32-bit number on the limit is in the range, and its neighbours outside are not") {
	ValueRecord record({ number(0.9, 1.1) }, 10);
	for (const double value : { static_cast<double>(0.9F), static_cast<double>(1.1F), 0.8999, 1.1001, 0.8999999 }) {
		add(record, value);
	}
	CHECK(record.figures()[0].parts[0].outside.steps == 3);
	// A whole limit is exact, so nothing below it is on it.
	ValueRecord whole({ number(0.0, 16'000'000.0) }, 10);
	add(whole, 16'000'001.0);
	CHECK(whole.figures()[0].is_outside());

	// 0.6 and 0.8 have the length 1, but not in 32 bits.
	WatchedValue push{ "Boat", "push", -INFINITE, 1.0, true, ValueKind::VECTOR2 };
	ValueRecord length({ push }, 10);
	const double x = 0.6F;
	const double y = 0.8F;
	for (const double more : { 1.0, 1.00001 }) {
		length.begin_step(100);
		length.set(0, { ValueKind::VECTOR2, { x * more, y * more, std::sqrt(x * x + y * y) * more } });
	}
	REQUIRE(length.figures()[0].parts[2].outside.first_ones.size() == 1);
	CHECK(length.figures()[0].parts[2].outside.first_ones[0].first == 2);
}

TEST_CASE("NaN and infinity count as outside, and spoil no figure") {
	ValueRecord record({ number(0.0) }, 10);
	for (const double value : { 1.0, NAN_NUMBER, -INFINITE, 3.0 }) {
		add(record, value);
	}
	const PartFigures &part = record.figures()[0].parts[0];
	CHECK(part.mean == 2.0);
	CHECK(part.largest == 3.0);
	CHECK(part.not_finite.steps == 2);
	CHECK(part.outside.steps == 2);
	ValueRecord never({ number() }, 1);
	add(never, NAN_NUMBER);
	CHECK(text_of(never) == "Boat speed\n  never a finite number\n    not a number or infinite in 1 step: 1 (not a number)");
}

TEST_CASE("a full record keeps the newest lines and every figure") {
	ValueRecord record({ number(0.0, 5.0) }, 100, 4);
	for (int step = 1; step <= 10; ++step) {
		add(record, step == 2 ? 50.0 : step == 9 ? NAN_NUMBER : 1.0);
	}
	CHECK(record.dropped() == 6);
	CHECK(record.figures()[0].parts[0].largest_step == 2);
	CHECK(record.figures()[0].parts[0].outside.steps == 2);
	const ValueRecord::Lines lines = record.lines(1, 100, 100);
	CHECK(lines.first == 7);
	CHECK(lines_text(lines).text == "step, physics frame | Boat speed\n7, 106 | 1\n8, 107 | 1\n9, 108 | not a number\n10, 109 | 1");
	CHECK(record.lines(8, 9, 100).frames.size() == 2);
	CHECK(record.lines(7, 10, 3).frames.size() == 3);
	CHECK(record.lines(1, 3, 100).frames.empty());
	CHECK(record.lines(11, 12, 100).frames.empty());
}

TEST_CASE("only eight stretches are named, and all are counted") {
	ValueRecord record({ number(0.0, 5.0) }, 100);
	for (int step = 1; step <= 40; ++step) {
		add(record, step % 2 == 0 ? 6.0 : 1.0);
	}
	const Stretches &outside = record.figures()[0].parts[0].outside;
	CHECK(outside.first_ones.size() == 8);
	CHECK(outside.count == 20);
	CHECK(outside.steps == 20);
	CHECK(text_of(record).ends_with("16 (6), and 12 more times"));
}

TEST_CASE("the range of a vector is that of its length") {
	WatchedValue value = number(0.0, 5.0);
	value.kind = ValueKind::VECTOR2;
	ValueRecord record({ value }, 10);
	record.begin_step(1);
	record.set(0, { ValueKind::VECTOR2, { -30.0, 40.0, 50.0 } });
	CHECK(record.figures()[0].parts[0].outside.steps == 0);
	CHECK(record.figures()[0].parts[2].outside.steps == 1);
}

TEST_CASE("a step without a value is no value") {
	WatchedValue late = number(1.0);
	late.kind = ValueKind::NONE;
	ValueRecord record({ late }, 10);
	record.begin_step(1);
	record.set_missing(0, NoValue::NO_NODE);
	record.look_between(0, { ValueKind::NONE, {} });
	record.begin_step(2);
	record.set(0, { ValueKind::VECTOR3, { 0.0, 0.0, 2.0, 2.0 } });
	record.begin_step(3);
	record.set(0, { ValueKind::NUMBER, { 0.0 } });
	const ValueFigures &figures = record.figures()[0];
	CHECK(figures.no_node.steps == 1);
	CHECK(figures.no_value.steps == 1);
	CHECK_FALSE(figures.is_outside());
	CHECK(lines_text(record.lines(1, 3, 3)).text == "step, physics frame | Boat speed: x, y, z, length\n1, 1 | -\n2, 2 | 0, 0, 2, 2\n3, 3 | -");
}

TEST_CASE("a range that came too late for a colour says so") {
	WatchedValue late = number(0.0, 0.5);
	late.kind = ValueKind::NONE;
	ValueRecord record({ late }, 10);
	record.begin_step(1);
	record.set(0, { ValueKind::COLOUR, { 1.0, 1.0, 1.0, 1.0 } });
	CHECK_FALSE(record.figures()[0].is_outside());
	CHECK(text_of(record).ends_with("the range had no effect: name one part, such as speed:r"));
}

TEST_CASE("a value that changes between the steps is a note and no fault") {
	ValueRecord record({ number(0.0, 5.0) }, 10);
	add(record, 1.0);
	record.look_between(0, { ValueKind::NUMBER, { 1.0 } });
	CHECK(record.figures()[0].changed_between == 0);
	record.look_between(0, { ValueKind::NUMBER, { 60.0 } });
	CHECK(record.figures()[0].changed_between == 1);
	CHECK_FALSE(record.figures()[0].is_outside());
	add(record, NAN_NUMBER);
	record.look_between(0, { ValueKind::NUMBER, { NAN_NUMBER } });
	CHECK(record.figures()[0].changed_between == 1);
}

TEST_CASE("a number is written as a person reads it") {
	CHECK(figure_text(static_cast<double>(0.2F)) == "0.2");
	CHECK(figure_text(1234567890.0) == "1234567890");
	CHECK(figure_text(-0.0) == "0");
	CHECK(figure_text(1e300) == "1e+300");
	CHECK(figure_text(-INFINITE) == "minus infinite");
}
