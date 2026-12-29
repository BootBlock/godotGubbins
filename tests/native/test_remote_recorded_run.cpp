// Pins the bytes in which a record goes to the program that compares it. The regressions each catches: a large whole number
// that loses its last digits, a step without a value that comes back as 0, a record that forgets which steps are left, and
// damaged bytes that are read past their end.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

#include "modules/remote/logic/recorded_run.h"

using namespace gubbins::remote;

namespace {

constexpr std::int64_t LARGE = 9007199254740993;

/// Two values, four steps, and room for the last two of them.
ValueRecord sample() {
	ValueRecord record({ { "Boat", "seed" }, { "Boat", "push", 0.0, 0.0, false, ValueKind::VECTOR2 } }, 4, 16);
	for (std::int64_t step = 1; step <= 4; ++step) {
		record.begin_step(100 + step);
		record.set_rate(step < 3 ? 60 : 120);
		Reading seed{ ValueKind::NUMBER, { static_cast<double>(LARGE) }, Precision::WHOLE, LARGE + step };
		record.set(0, seed);
		if (step == 3) {
			record.set_missing(1, NoValue::OTHER_TYPE);
		} else {
			record.set(1, { ValueKind::VECTOR2, { std::numeric_limits<double>::quiet_NaN(), 0.1, 5.0 } });
		}
		record.add_input(77);
	}
	return record;
}

} // namespace

TEST_CASE("a record comes back as it was") {
	const std::optional<RecordedRun> run = unpacked_run(packed_run(sample()));
	REQUIRE(run.has_value());
	REQUIRE(run->rates.size() == 2);
	CHECK(run->rates[1].step == 3);
	CHECK(run->rates[1].ticks == 120);
	CHECK(run->first_frame == 101);
	CHECK(run->steps == 4);
	// The kind of the first value was not known, so its numbers had the room of any kind.
	REQUIRE(run->first == 3);
	CHECK(run->reading(3, 0).whole == LARGE + 3);
	CHECK(run->reading(3, 1).kind == ValueKind::NONE);
	CHECK(run->reading(3, 1).why_none == NoValue::OTHER_TYPE);
	REQUIRE(run->values.size() == 2);
	CHECK(run->values[1].property == "push");
	CHECK(run->reading(4, 0).whole == LARGE + 4);
	CHECK(run->reading(4, 0).precision == Precision::WHOLE);
	CHECK(run->reading(4, 1).precision == Precision::MEASURED);
	CHECK(std::isnan(run->reading(4, 1).parts[0]));
	CHECK(run->reading(4, 1).parts[1] == 0.1);
	REQUIRE(run->inputs.size() == 4);
	CHECK(run->inputs[0].step == 2);
	CHECK(run->inputs[3].what == 77);
}

TEST_CASE("a step without a value has none on the other side") {
	ValueRecord record({ { "Boat", "speed" }, { "Boat", "never" } }, 2);
	record.begin_step(1);
	record.set_missing(0, NoValue::NO_NODE);
	record.set_missing(1, NoValue::NO_NODE);
	record.begin_step(2);
	record.set(0, { ValueKind::NUMBER, { 0.0 } });
	record.set_missing(1, NoValue::NO_NODE);
	const std::optional<RecordedRun> run = unpacked_run(packed_run(record));
	REQUIRE(run.has_value());
	CHECK(run->reading(1, 0).kind == ValueKind::NONE);
	CHECK(run->reading(2, 0).kind == ValueKind::NUMBER);
	CHECK(run->reading(2, 1).kind == ValueKind::NONE);
}

TEST_CASE("damaged bytes are no record") {
	const std::string whole = packed_run(sample());
	for (std::size_t size = 0; size < whole.size(); ++size) {
		CHECK_FALSE(unpacked_run(whole.substr(0, size)).has_value());
	}
	CHECK_FALSE(unpacked_run(whole + "x").has_value());
	// Any byte may be wrong. It is then another record or none, but nothing is read past the end.
	for (std::size_t at = 0; at < whole.size(); ++at) {
		std::string damaged = whole;
		damaged[at] = static_cast<char>(0xFF);
		if (const std::optional<RecordedRun> run = unpacked_run(damaged)) {
			CHECK(run->readings.size() <= whole.size());
		}
	}
}

TEST_CASE("an input has one number on every system") {
	CHECK(input_number("") == 14695981039346656037U);
	CHECK(input_number("a") == 0xaf63dc4c8601ec8cU);
}
