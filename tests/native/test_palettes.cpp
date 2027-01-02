// Pins that each palette can be read by everybody. The regressions each catches: a colour of a text, a state or a
// curve, whose name has it too, that is too faint on its ground; and two lines of one graph that a person with one of the three common
// kinds of colour blindness cannot tell apart.
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>

#include "core/palettes.h"

using gubbins::PaletteEntry;
using gubbins::PaletteTable;

namespace {

using Channels = std::array<double, 3>;
using Matrix = std::array<Channels, 3>;

double to_linear(double encoded) {
	return encoded <= 0.04045 ? encoded / 12.92 : std::pow((encoded + 0.055) / 1.055, 2.4);
}

/// `entry` as linear light, drawn over `ground` where it is not opaque: the engine blends the encoded channels.
Channels light_of(const PaletteEntry &entry, const PaletteEntry &ground) {
	const auto over = [&](double colour, double below) { return to_linear(below + (colour - below) * entry.a); };
	return { over(entry.r, ground.r), over(entry.g, ground.g), over(entry.b, ground.b) };
}

double weigh(const Channels &weights, const Channels &light) {
	return weights[0] * light[0] + weights[1] * light[1] + weights[2] * light[2];
}

/// The contrast ratio of WCAG 2.2.
double contrast(const Channels &one, const Channels &other) {
	constexpr Channels LUMINANCE{ 0.2126, 0.7152, 0.0722 };
	const double first = weigh(LUMINANCE, one);
	const double second = weigh(LUMINANCE, other);
	return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

/// How a person sees linear light: with normal sight, then without the long, the middle and the short cones (the full
/// strength matrices of Machado, Oliveira and Fernandes, 2009).
constexpr std::array<Matrix, 4> SIGHTS{ {
		{ { { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 } } },
		{ { { 0.152286, 1.052583, -0.204868 }, { 0.114503, 0.786281, 0.099216 }, { -0.003882, -0.048116, 1.051998 } } },
		{ { { 0.367322, 0.860646, -0.227968 }, { 0.280085, 0.672501, 0.047413 }, { -0.011820, 0.042940, 0.968881 } } },
		{ { { 1.255528, -0.076749, -0.178779 }, { -0.078411, 0.930809, 0.147602 }, { 0.004733, 0.691367, 0.303900 } } },
} };

Channels seen_with(const Matrix &sight, const Channels &light) {
	Channels seen{};
	std::ranges::transform(sight, seen.begin(), [&](const Channels &row) { return std::clamp(weigh(row, light), 0.0, 1.0); });
	return seen;
}

/// Linear light in OKLab (Ottosson, 2020), where equal distances look about equally different.
Channels oklab(const Channels &light) {
	const Channels cones{
		std::cbrt(weigh({ 0.4122214708, 0.5363325363, 0.0514459929 }, light)),
		std::cbrt(weigh({ 0.2119034982, 0.6806995451, 0.1073969566 }, light)),
		std::cbrt(weigh({ 0.0883024619, 0.2817188376, 0.6299787005 }, light)),
	};
	return {
		weigh({ 0.2104542553, 0.7936177850, -0.0040720468 }, cones),
		weigh({ 1.9779984951, -2.4285922050, 0.4505937099 }, cones),
		weigh({ 0.0259040371, 0.7827717662, -0.8086757660 }, cones),
	};
}

/// The least distance of two colours over the four kinds of sight.
double least_distance(const Channels &one, const Channels &other) {
	double least = 1.0;
	for (const Matrix &sight : SIGHTS) {
		const Channels first = oklab(seen_with(sight, one));
		const Channels second = oklab(seen_with(sight, other));
		least = std::min(least, std::hypot(first[0] - second[0], first[1] - second[1], first[2] - second[2]));
	}
	return least;
}

void check_contrast(std::span<const gubbins::PaletteRole> roles, double least) {
	for (const PaletteTable &palette : gubbins::PALETTES) {
		const PaletteEntry &ground = palette[gubbins::ROLE_BACKGROUND];
		for (const gubbins::PaletteRole role : roles) {
			CAPTURE(&palette - gubbins::PALETTES.data());
			CAPTURE(std::string(palette[role].role));
			CHECK(contrast(light_of(palette[role], ground), light_of(ground, ground)) >= least);
		}
	}
}

} // namespace

TEST_CASE("each text and state colour is read on the ground of its palette") {
	// The names of the curves of a graph, and of its budget, have the colours of their lines.
	constexpr std::array ROLES_OF_TEXT{ gubbins::ROLE_TEXT, gubbins::ROLE_TEXT_MUTED, gubbins::ROLE_GOOD,
		gubbins::ROLE_WARNING, gubbins::ROLE_BAD, gubbins::ROLE_GRAPH_LINE, gubbins::ROLE_GRAPH_LINE_2,
		gubbins::ROLE_GRAPH_LINE_3, gubbins::ROLE_BUDGET_LINE, gubbins::ROLE_MEAN, gubbins::ROLE_WORST };
	check_contrast(ROLES_OF_TEXT, 4.5);
}

TEST_CASE("each mark that no word names stands out from the ground of its palette") {
	constexpr std::array ROLES_OF_LINES{ gubbins::ROLE_ACCENT };
	check_contrast(ROLES_OF_LINES, 3.0);
}

TEST_CASE("the lines of one graph are told apart with every kind of colour sight") {
	constexpr double LEAST = 0.12;
	constexpr std::array LINES{ gubbins::ROLE_GRAPH_LINE, gubbins::ROLE_GRAPH_LINE_2, gubbins::ROLE_GRAPH_LINE_3 };
	for (const PaletteTable &palette : gubbins::PALETTES) {
		const PaletteEntry &ground = palette[gubbins::ROLE_BACKGROUND];
		for (std::size_t one = 0; one < LINES.size(); ++one) {
			for (std::size_t other = one + 1; other < LINES.size(); ++other) {
				CAPTURE(&palette - gubbins::PALETTES.data());
				CAPTURE(one);
				CAPTURE(other);
				CHECK(least_distance(light_of(palette[LINES[one]], ground), light_of(palette[LINES[other]], ground)) >= LEAST);
			}
		}
	}
}

TEST_CASE("mean and worst are told apart from each other, and from the frame time that they stand over") {
	constexpr double LEAST = 0.12;
	// The curve is an area with an edge, and the two are level lines, so the shape helps.
	constexpr double LEAST_FROM_CURVE = 0.1;
	for (const PaletteTable &palette : gubbins::PALETTES) {
		const PaletteEntry &ground = palette[gubbins::ROLE_BACKGROUND];
		const auto light = [&](gubbins::PaletteRole role) { return light_of(palette[role], ground); };
		CAPTURE(&palette - gubbins::PALETTES.data());
		CHECK(least_distance(light(gubbins::ROLE_MEAN), light(gubbins::ROLE_WORST)) >= LEAST);
		CHECK(least_distance(light(gubbins::ROLE_MEAN), light(gubbins::ROLE_GRAPH_LINE)) >= LEAST_FROM_CURVE);
		CHECK(least_distance(light(gubbins::ROLE_WORST), light(gubbins::ROLE_GRAPH_LINE)) >= LEAST_FROM_CURVE);
	}
}
