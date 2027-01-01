// Pins load_order, the order in which changed scripts load again. The regressions each catches: a script that extends a
// changed one and is not loaded again, so that its objects have the old places of their variables; one that loads before
// its base; and a walk that never ends where two files extend classes of each other.
#include <doctest/doctest.h>

#include "core/logic/load_order.h"

using gubbins::logic::load_order;
using gubbins::logic::ScriptBases;
using Names = std::vector<std::string>;

TEST_CASE("what extends a changed script comes with it, after its base") {
	const ScriptBases bases{ { "a_tug", { "m_boat" } }, { "b_big_tug", { "a_tug" } }, { "m_boat", { "z_thing" } }, { "z_thing", {} }, { "c_car", { "z_thing" } } };
	CHECK(load_order(bases, { "m_boat" }) == Names{ "m_boat", "a_tug", "b_big_tug" });
	CHECK(load_order(bases, { "b_big_tug" }) == Names{ "b_big_tug" });
	CHECK(load_order(bases, { "a_tug", "z_thing" }).front() == "z_thing");
	CHECK(load_order(bases, { "a_tug", "z_thing" }).size() == 5);
}

TEST_CASE("files that extend classes of each other come once each") {
	CHECK(load_order({ { "a", { "b" } }, { "b", { "a" } } }, { "a" }).size() == 2);
	CHECK(load_order({ { "a", { "b" } }, { "b", { "a" } } }, { "b" }).size() == 2);
	// "y" is looked at on the way from "x" to its other base, before anybody knows that "x" follows "z".
	CHECK(load_order({ { "x", { "y", "z" } }, { "y", { "x" } }, { "z", {} } }, { "z" }) == Names{ "z", "y", "x" });
}
