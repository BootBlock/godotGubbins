// Pins ThreadPlaces, the places of the threads that record cost scopes. The regressions each catches: the main thread
// given another thread's place or refused its own; a place handed to two threads at once; a thread refused while every
// place was taken refused for life, recording nothing after places free (it must ask again once one is given back);
// a refused thread asking (and locking) again while no place has been given back; and refusals left uncounted.
#include <doctest/doctest.h>

#include "modules/capture/logic/thread_places.h"

using gubbins::capture::ThreadPlaces;

TEST_CASE("the main thread takes the first place and every other thread one of the rest") {
	ThreadPlaces places(3);
	ThreadPlaces::Standing main;
	REQUIRE(places.take(true, main));
	CHECK(main.place == 0);
	ThreadPlaces::Standing first;
	ThreadPlaces::Standing second;
	REQUIRE(places.take(false, first));
	REQUIRE(places.take(false, second));
	CHECK(first.place == 1);
	CHECK(second.place == 2);
	CHECK(places.refusals() == 0);
}

TEST_CASE("a thread refused while every place is taken asks again once a place is given back, and only then") {
	ThreadPlaces places(2);
	ThreadPlaces::Standing holder;
	REQUIRE(places.take(false, holder));
	ThreadPlaces::Standing late;
	CHECK(places.may_ask(late)); // it never asked
	CHECK_FALSE(places.take(false, late));
	CHECK(late.place == ThreadPlaces::NO_PLACE);
	CHECK(places.refusals() == 1);
	CHECK_FALSE(places.may_ask(late)); // nothing given back: its scopes find no place with no lock

	places.give_back(holder);
	CHECK(holder.place == ThreadPlaces::NO_PLACE);
	REQUIRE(places.may_ask(late));
	REQUIRE(places.take(false, late));
	CHECK(late.place == 1);
	CHECK(places.refusals() == 1);
}

TEST_CASE("a thread that asks again in vain is refused again and waits for the next place given back") {
	ThreadPlaces places(2);
	ThreadPlaces::Standing holder;
	ThreadPlaces::Standing late;
	REQUIRE(places.take(false, holder));
	CHECK_FALSE(places.take(false, late));
	places.give_back(holder);
	ThreadPlaces::Standing quicker;
	REQUIRE(places.take(false, quicker)); // takes the place first
	REQUIRE(places.may_ask(late));
	CHECK_FALSE(places.take(false, late));
	CHECK(places.refusals() == 2);
	CHECK_FALSE(places.may_ask(late));
	places.give_back(quicker);
	CHECK(places.may_ask(late));
}

TEST_CASE("the main thread's place is its own, never another thread's") {
	ThreadPlaces places(1);
	ThreadPlaces::Standing worker;
	CHECK_FALSE(places.take(false, worker));
	ThreadPlaces::Standing main;
	REQUIRE(places.take(true, main));
	CHECK(main.place == 0);
	places.give_back(worker); // holds none: nothing changes
	ThreadPlaces::Standing again;
	CHECK_FALSE(places.take(true, again));
}
