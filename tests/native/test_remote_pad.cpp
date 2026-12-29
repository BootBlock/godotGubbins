// Pins the names of the parts of a gamepad. The regressions it catches: a name that presses another button, and a stick
// that is taken for the button in it.
#include <doctest/doctest.h>

#include <string>

#include "modules/remote/logic/pad.h"

using namespace gubbins::remote;

TEST_CASE("each part of a gamepad has its name") {
	const auto is = [](const char *name, PadPart::Kind kind, int number) {
		const auto part = pad_part(name);
		return part.has_value() && part->kind == kind && part->number == number;
	};
	CHECK(is("A", PadPart::Kind::BUTTON, 0));
	CHECK(is("B", PadPart::Kind::BUTTON, 1));
	CHECK(is("x", PadPart::Kind::BUTTON, 2));
	CHECK(is("Y", PadPart::Kind::BUTTON, 3));
	CHECK(is("Back", PadPart::Kind::BUTTON, 4));
	CHECK(is("Guide", PadPart::Kind::BUTTON, 5));
	CHECK(is("start", PadPart::Kind::BUTTON, 6));
	CHECK(is("ls", PadPart::Kind::BUTTON, 7));
	CHECK(is("RS", PadPart::Kind::BUTTON, 8));
	CHECK(is("LB", PadPart::Kind::BUTTON, 9));
	CHECK(is("RB", PadPart::Kind::BUTTON, 10));
	CHECK(is("Up", PadPart::Kind::BUTTON, 11));
	CHECK(is("Down", PadPart::Kind::BUTTON, 12));
	CHECK(is("Left", PadPart::Kind::BUTTON, 13));
	CHECK(is("Right", PadPart::Kind::BUTTON, 14));
	CHECK(is("LT", PadPart::Kind::TRIGGER, 4));
	CHECK(is("RT", PadPart::Kind::TRIGGER, 5));
	CHECK(is("Left Stick", PadPart::Kind::STICK, 0));
	CHECK(is("right stick", PadPart::Kind::STICK, 2));
	CHECK_FALSE(pad_part("").has_value());
	CHECK_FALSE(pad_part("left").value().kind == PadPart::Kind::STICK);
	CHECK_FALSE(pad_part("left sticks").has_value());
	CHECK(pad_names().find("LT, RT, LS") != std::string::npos);
}
