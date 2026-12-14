// Pins the value keys and their text. The regressions each catches: two values that show the same text with different
// keys (a row rewritten for nothing) or different text with one key (a row left stale); text that differs from the
// value rounded to its places (checked against the C library's own formatting); a byte scale that switches anywhere but
// where the rounded figure reaches 1024, or two scales that share a key; thousands separators misplaced (at 0, 999,
// 1,000, 1,000,000 and below 0); a "-0"; a precision outside 0 to 4 that is not clamped; a write past the caller's
// capacity; text longer than MAX_FORMATTED; NaN or infinity shown as a number; and a character outside FORMAT_ALPHABET
// (a view that draws values from glyphs looked up once would draw nothing for it).
#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <random>
#include <string>

#include "core/logic/value_format.h"

using gubbins::logic::format;
using gubbins::logic::FORMAT_ALPHABET;
using gubbins::logic::MAX_FORMATTED;
using gubbins::logic::quantise;
using gubbins::logic::UNAVAILABLE;
using gubbins::logic::ValueUnit;

namespace {

constexpr std::array<ValueUnit, 6> UNITS{ ValueUnit::NONE, ValueUnit::MILLISECONDS, ValueUnit::COUNT, ValueUnit::BYTES,
	ValueUnit::PERCENT, ValueUnit::FRAMES_PER_SECOND };

/// The text of `value` as `unit` shows it with `precision` places.
std::string shown(double value, ValueUnit unit, int precision) {
	std::array<char, MAX_FORMATTED> buffer{};
	const std::size_t length = format(quantise(value, unit, precision), unit, precision, buffer.data(), buffer.size());
	return std::string(buffer.data(), length);
}

/// `value` with `places` decimals by the C library, which rounds the exact binary value.
std::string printed(double value, int places) {
	std::array<char, 128> buffer{};
	const int length = std::snprintf(buffer.data(), buffer.size(), "%.*f", places, value);
	return std::string(buffer.data(), static_cast<std::size_t>(length));
}

/// Whether `value` scaled to `places` decimals sits so near a half that two correct roundings may differ.
bool near_tie(double value, int places) {
	const double scaled = std::fabs(value) * std::pow(10.0, places);
	const double fraction = scaled - std::floor(scaled);
	return std::fabs(fraction - 0.5) < 1e-6;
}

} // namespace

TEST_CASE("the text is the value rounded to its places, with the unit") {
	CHECK(shown(16.666, ValueUnit::MILLISECONDS, 2) == "16.67 ms");
	CHECK(shown(0.05, ValueUnit::MILLISECONDS, 2) == "0.05 ms");
	CHECK(shown(42.46, ValueUnit::PERCENT, 1) == "42.5 %");
	CHECK(shown(143.7, ValueUnit::FRAMES_PER_SECOND, 0) == "144 fps");
	CHECK(shown(143.7, ValueUnit::FRAMES_PER_SECOND, 1) == "143.7 fps");
	CHECK(shown(3.14159, ValueUnit::NONE, 3) == "3.142");
	CHECK(shown(-2.5, ValueUnit::MILLISECONDS, 1) == "-2.5 ms");
	CHECK(shown(-0.004, ValueUnit::MILLISECONDS, 2) == "0.00 ms"); // never "-0.00"
	CHECK(shown(12345.4, ValueUnit::COUNT, 3) == "12,345"); // a count is whole whatever the precision
	CHECK(shown(834.0, ValueUnit::BYTES, 1) == "834 B");
	CHECK(shown(512.0 * 1024.0 * 1024.0, ValueUnit::BYTES, 1) == "512.0 MiB");
	CHECK(shown(1.5 * 1024.0 * 1024.0 * 1024.0 * 1024.0, ValueUnit::BYTES, 2) == "1.50 TiB");
	CHECK(shown(-3.0 * 1024.0, ValueUnit::BYTES, 1) == "-3.0 KiB");

	std::mt19937 random(11);
	std::uniform_real_distribution<double> exponent(-3.0, 9.0);
	for (int index = 0; index < 20000; ++index) {
		const double value = std::pow(10.0, exponent(random)) * (index % 3 == 0 ? -1.0 : 1.0);
		const int places = index % 5;
		if (near_tie(value, places)) {
			continue;
		}
		std::string expected = printed(value, places);
		if (expected.find_first_not_of("-0.") == std::string::npos && expected[0] == '-') {
			expected.erase(0, 1); // the C library writes "-0.00"; a row never does
		}
		REQUIRE(shown(value, ValueUnit::MILLISECONDS, places) == expected + " ms");
		REQUIRE(shown(value, ValueUnit::NONE, places) == expected);
	}
}

TEST_CASE("two values share a key if and only if they show the same text") {
	std::mt19937 random(5);
	std::uniform_real_distribution<double> exponent(-4.0, 14.0);
	std::uniform_int_distribution<int> nudge(-3, 3);
	for (const ValueUnit unit : UNITS) {
		for (int precision = 0; precision <= 4; ++precision) {
			std::map<std::int64_t, std::string> text_of_key;
			std::map<std::string, std::int64_t> key_of_text;
			double value = 1.0;
			for (int index = 0; index < 6000; ++index) {
				// Mostly fresh values, sometimes a hair from the last, so neighbouring values meet often.
				value = index % 2 == 0 ? std::pow(10.0, exponent(random)) * (index % 7 == 0 ? -1.0 : 1.0)
									   : value + static_cast<double>(nudge(random)) * std::pow(10.0, -precision) * 0.3;
				const std::int64_t key = quantise(value, unit, precision);
				const std::string text = shown(value, unit, precision);
				const auto [by_key, key_new] = text_of_key.emplace(key, text);
				REQUIRE(by_key->second == text);
				const auto [by_text, text_new] = key_of_text.emplace(text, key);
				REQUIRE(by_text->second == key);
				CHECK(key_new == text_new);
			}
		}
	}
}

TEST_CASE("bytes move up a scale where the rounded figure would reach 1024") {
	constexpr double KIB = 1024.0;
	CHECK(shown(1023.0, ValueUnit::BYTES, 1) == "1023 B");
	CHECK(shown(1023.4, ValueUnit::BYTES, 1) == "1023 B");
	CHECK(shown(1023.6, ValueUnit::BYTES, 1) == "1.0 KiB");
	CHECK(shown(1024.0, ValueUnit::BYTES, 1) == "1.0 KiB");
	CHECK(shown(1023.0 * KIB, ValueUnit::BYTES, 1) == "1023.0 KiB");
	CHECK(shown(1023.94 * KIB, ValueUnit::BYTES, 1) == "1023.9 KiB");
	CHECK(shown(1023.96 * KIB, ValueUnit::BYTES, 1) == "1.0 MiB");
	CHECK(shown(1023.96 * KIB, ValueUnit::BYTES, 2) == "1023.96 KiB"); // more places, still under 1024
	CHECK(shown(KIB * KIB * KIB, ValueUnit::BYTES, 0) == "1 GiB");
	CHECK(shown(5000.0 * KIB * KIB * KIB * KIB, ValueUnit::BYTES, 1) == "5000.0 TiB"); // TiB is the last scale
	// A scale is part of the key: "1.0 KiB" and a byte figure of the same digits never share one.
	CHECK(quantise(1024.0, ValueUnit::BYTES, 1) != quantise(10.0, ValueUnit::BYTES, 1));
	CHECK(quantise(KIB * KIB, ValueUnit::BYTES, 0) != quantise(KIB, ValueUnit::BYTES, 0));
	CHECK(quantise(-KIB, ValueUnit::BYTES, 0) != quantise(KIB, ValueUnit::BYTES, 0));
}

TEST_CASE("a count groups its thousands") {
	CHECK(shown(0.0, ValueUnit::COUNT, 0) == "0");
	CHECK(shown(999.0, ValueUnit::COUNT, 0) == "999");
	CHECK(shown(1000.0, ValueUnit::COUNT, 0) == "1,000");
	CHECK(shown(99999.0, ValueUnit::COUNT, 0) == "99,999");
	CHECK(shown(100000.0, ValueUnit::COUNT, 0) == "100,000");
	CHECK(shown(1000000.0, ValueUnit::COUNT, 0) == "1,000,000");
	CHECK(shown(-1234567.0, ValueUnit::COUNT, 0) == "-1,234,567");
	CHECK(shown(-999.0, ValueUnit::COUNT, 0) == "-999");
	CHECK(shown(-0.4, ValueUnit::COUNT, 0) == "0");
	// Only a count is grouped.
	CHECK(shown(12345.0, ValueUnit::MILLISECONDS, 0) == "12345 ms");
}

TEST_CASE("a precision outside 0 to 4 is clamped") {
	CHECK(shown(1.23456789, ValueUnit::NONE, 9) == "1.2346");
	CHECK(quantise(1.23456789, ValueUnit::NONE, 9) == quantise(1.23456789, ValueUnit::NONE, 4));
	CHECK(shown(1.6, ValueUnit::NONE, -3) == "2");
	CHECK(quantise(1.6, ValueUnit::NONE, -3) == quantise(1.6, ValueUnit::NONE, 0));
}

TEST_CASE("a value that is not a number or is infinite is unavailable") {
	for (const ValueUnit unit : UNITS) {
		CHECK(quantise(std::numeric_limits<double>::quiet_NaN(), unit, 1) == UNAVAILABLE);
		CHECK(quantise(std::numeric_limits<double>::infinity(), unit, 1) == UNAVAILABLE);
		CHECK(quantise(-std::numeric_limits<double>::infinity(), unit, 1) == UNAVAILABLE);
		CHECK(quantise(-std::numeric_limits<double>::max(), unit, 1) != UNAVAILABLE);
		CHECK(shown(std::numeric_limits<double>::quiet_NaN(), unit, 1) == "---");
	}
}

TEST_CASE("the longest text of every unit fits MAX_FORMATTED") {
	for (const ValueUnit unit : UNITS) {
		for (int precision = 0; precision <= 4; ++precision) {
			for (const double value : { -std::numeric_limits<double>::max(), -1.0e300, -9.99999e14, -1023.6 }) {
				std::array<char, 128> buffer{};
				const std::int64_t key = quantise(value, unit, precision);
				const std::size_t length = format(key, unit, precision, buffer.data(), buffer.size());
				CHECK(length <= MAX_FORMATTED);
				CHECK(length > 0);
			}
		}
	}
	// A key from nowhere still fits.
	std::array<char, 128> buffer{};
	CHECK(format(std::numeric_limits<std::int64_t>::max(), ValueUnit::COUNT, 0, buffer.data(), buffer.size()) <=
			MAX_FORMATTED);
	CHECK(format(-std::numeric_limits<std::int64_t>::max(), ValueUnit::BYTES, 4, buffer.data(), buffer.size()) <=
			MAX_FORMATTED);
}

TEST_CASE("a small buffer takes the start of the text and nothing past its capacity") {
	std::array<char, 8> buffer{};
	buffer.fill('#');
	const std::int64_t key = quantise(1234567.0, ValueUnit::COUNT, 0);
	CHECK(format(key, ValueUnit::COUNT, 0, buffer.data(), 5) == 5);
	CHECK(std::string(buffer.data(), 5) == "1,234");
	CHECK(buffer[5] == '#');
	CHECK(format(key, ValueUnit::COUNT, 0, buffer.data(), 0) == 0);
	CHECK(buffer[0] == '1');
	CHECK(format(UNAVAILABLE, ValueUnit::COUNT, 0, buffer.data(), 2) == 2);
	CHECK(std::string(buffer.data(), 2) == "--");
	CHECK(buffer[2] == '2');
}

TEST_CASE("every character of every unit's text is in FORMAT_ALPHABET") {
	std::mt19937_64 random(20261214);
	std::uniform_real_distribution<double> exponent(-6.0, 16.0);
	std::bernoulli_distribution negative(0.3);
	for (const ValueUnit unit : UNITS) {
		for (int precision = 0; precision <= 4; ++precision) {
			for (int sample = 0; sample < 2000; ++sample) {
				const double magnitude = std::pow(10.0, exponent(random));
				const double value = negative(random) ? -magnitude : magnitude;
				for (const char written : shown(value, unit, precision)) {
					CHECK_MESSAGE(FORMAT_ALPHABET.find(written) != std::string_view::npos, written);
				}
			}
			for (const char written : shown(std::nan(""), unit, precision)) {
				CHECK(FORMAT_ALPHABET.find(written) != std::string_view::npos);
			}
		}
	}
}
