#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>

#include <doctest/doctest.h>

#include "modules/remote/logic/watch_events.h"
#include "modules/remote/logic/watch_limits.h"

using namespace gubbins::remote;

namespace {

constexpr std::int64_t SECOND = 1'000'000;
constexpr double NO_VALUE = std::numeric_limits<double>::quiet_NaN();

WatchEvents events_with(std::int64_t most_a_minute, std::size_t most_bytes = 1 << 20) {
	WatchEvents events;
	events.set_limits({ most_a_minute, most_bytes });
	events.add_watch(1, true);
	return events;
}

std::shared_ptr<const WatchRecord> record_of(std::size_t numbers) {
	auto record = std::make_shared<WatchRecord>();
	record->values.resize(numbers);
	return record;
}

} // namespace

TEST_CASE("a condition that stays true is one event with its worst value") {
	WatchEvents events = events_with(30);
	const std::int64_t number = events.begin(1, SECOND, 12.0);
	for (std::int64_t frame = 0; frame < 3'600; ++frame) {
		events.go_on(number, frame == 1'800 ? 40.0 : 13.0);
	}
	events.end(number, 61 * SECOND);
	REQUIRE(events.kept().size() == 1);
	CHECK(events.kept().front().worst == 40.0);
	CHECK(events.kept().front().ended_usec - events.kept().front().began_usec == 60 * SECOND);
	CHECK(events.tally(1).events == 1);
	CHECK(events.tally(1).held_back == 0);
}

TEST_CASE("an event that came once more stays one event, and is news again") {
	WatchEvents events = events_with(1);
	const std::int64_t number = events.begin(1, SECOND, NO_VALUE, "pressed");
	const std::int64_t told = events.tally(1).changed;
	CHECK(events.repeat(number, SECOND + SECOND / 2));
	REQUIRE(events.kept().size() == 1);
	CHECK(events.kept().front().count == 2);
	CHECK(events.kept().front().ended_usec == SECOND + SECOND / 2);
	CHECK(events.tally(1).events == 2);
	CHECK(events.tally(1).held_back == 0);
	CHECK(events.tally(1).changed > told);
	CHECK_FALSE(events.repeat(number + 1, 2 * SECOND));
}

TEST_CASE("a watch that fires in every frame for a minute goes on hold and goes on to count") {
	WatchEvents events = events_with(30);
	for (std::int64_t frame = 0; frame < 3'600; ++frame) {
		events.end(events.begin(1, frame * SECOND / 60, 10.0), frame * SECOND / 60);
	}
	CHECK(events.kept().size() == 30);
	CHECK(events.tally(1).events == 3'600);
	CHECK(events.tally(1).held_back == 3'570);
	CHECK(events.tally(1).hold_until_usec == 60 * SECOND);
	// The next minute takes events again.
	CHECK(events.begin(1, 60 * SECOND, 10.0) == 31);
	CHECK(events.tally(1).hold_until_usec == 0);
}

TEST_CASE("equal texts become one event, also while the watch is on hold") {
	WatchEvents events = events_with(1);
	CHECK(events.begin(1, SECOND, NO_VALUE, "no path to the door") == 1);
	CHECK(events.begin(1, 2 * SECOND, NO_VALUE, "another line") == 0);
	CHECK(events.begin(1, 3 * SECOND, NO_VALUE, "no path to the door", false, 5) == 0);
	REQUIRE(events.kept().size() == 1);
	CHECK(events.kept().front().count == 6);
	CHECK(events.kept().front().ended_usec == 3 * SECOND);
	CHECK(events.tally(1).held_back == 1);
	// The same text of another watch is an event of its own.
	events.add_watch(2, true);
	CHECK(events.begin(2, 4 * SECOND, NO_VALUE, "no path to the door") == 2);
}

TEST_CASE("full memory drops records before events, and never the first, the worst or the last event") {
	WatchEvents events = events_with(600, 32 * 1024);
	for (std::int64_t at = 0; at < 200; ++at) {
		const std::int64_t number = events.begin(1, at * SECOND / 10, at == 50 ? 99.0 : 10.0);
		events.end(number, at * SECOND / 10);
		events.add_record(number, record_of(500));
	}
	CHECK(events.bytes() <= 32 * 1024);
	const WatchTally &tally = events.tally(1);
	CHECK(tally.first == 1);
	CHECK(tally.worst == 51);
	CHECK(tally.last == 200);
	for (const std::int64_t number : { tally.first, tally.worst, tally.last }) {
		CHECK(events.find(number) != nullptr);
	}
	CHECK(events.find(tally.worst)->record != nullptr);
	CHECK(tally.records_dropped > 0);
	CHECK(static_cast<std::int64_t>(events.kept().size()) + tally.dropped == 200);

	// A record that cannot fit at all goes, and its event stays.
	events.add_record(tally.last, record_of(20'000));
	CHECK(events.bytes() <= 32 * 1024);
	CHECK(events.find(200) != nullptr);
}

TEST_CASE("the worst event of a figure where more is better has the smallest value") {
	WatchEvents events = events_with(30);
	events.add_watch(7, false);
	events.begin(7, 0, 50.0);
	events.begin(7, SECOND, 20.0);
	events.begin(7, 2 * SECOND, 40.0);
	CHECK(events.tally(7).worst == 2);
}

TEST_CASE("an answer spends characters that come back after five minutes") {
	SpentCharacters spent;
	CHECK(spent.left(0, 1'000) == 1'000);
	spent.spend(0, 700);
	spent.spend(100 * SECOND, 600);
	CHECK(spent.left(200 * SECOND, 1'000) == 0);
	CHECK(spent.left(300 * SECOND, 1'000) == 400);
	CHECK(spent.left(400 * SECOND, 1'000) == 1'000);
}

TEST_CASE("an agent changes a limit only within its range and the project's highest value") {
	WatchLimits limits;
	CHECK(limits.set(WatchLimit::WATCHES, 16).empty());
	CHECK(limits.set(WatchLimit::WATCHES, 17) == "`watches` is from 1 to 16.");
	CHECK(limits.set(WatchLimit::WATCHES, 0) != "");
	CHECK(limits[WatchLimit::WATCHES] == 16);

	limits.set_ceiling(WatchLimit::WATCHES, 4);
	CHECK(limits[WatchLimit::WATCHES] == 4);
	CHECK(limits.set(WatchLimit::WATCHES, 5).find("Project Settings") != std::string::npos);
	// No project can take a limit away or make it larger.
	limits.set_ceiling(WatchLimit::MEMORY_KIB, 1);
	CHECK(limits.highest(WatchLimit::MEMORY_KIB) == 64);
	limits.set_ceiling(WatchLimit::MEMORY_KIB, 1 << 30);
	CHECK(limits.highest(WatchLimit::MEMORY_KIB) == 8'192);

	CHECK(WatchLimits::named("answer_chars") == WatchLimit::ANSWER_CHARACTERS);
	CHECK(WatchLimits::named("size") == WatchLimit::COUNT);
}

TEST_CASE("an equal message is news again, and keeps its number") {
	WatchEvents events = events_with(30);
	REQUIRE(events.begin(1, SECOND, NO_VALUE, "the door is stuck") == 1);
	const std::int64_t told = events.tally(1).changed;
	CHECK(events.begin(1, 2 * SECOND, NO_VALUE, "the door is stuck") == 0);
	CHECK(events.tally(1).changed > told);
	REQUIRE(events.kept().size() == 1);
	CHECK(events.kept().front().change == events.tally(1).changed);
	CHECK(events.kept().front().count == 2);
}

TEST_CASE("a condition that stays true behind a hold becomes an event when the hold ends") {
	WatchEvents events = events_with(1);
	events.end(events.begin(1, SECOND, 10.0), SECOND);
	CHECK(events.begin(1, 2 * SECOND, 11.0) == 0);
	CHECK(events.begin_held(1, 30 * SECOND, 2 * SECOND, 50.0) == 0);
	CHECK(events.tally(1).held_worst == 50.0);
	const std::int64_t number = events.begin_held(1, 61 * SECOND, 2 * SECOND, 12.0);
	REQUIRE(number == 2);
	CHECK(events.find(number)->began_usec == 2 * SECOND);
	CHECK(events.tally(1).events == 2);
	CHECK(events.tally(1).held_back == 0);
}

TEST_CASE("the events of one press share one place for its picture") {
	WatchEvents events;
	events.set_limits({ 30, 1 << 20, 1'000 });
	constexpr std::int64_t WATCHES = 5;
	for (std::uint32_t watch = 1; watch <= WATCHES; ++watch) {
		events.add_watch(watch, true);
	}
	const auto press = [&events](std::int64_t at) {
		const auto file = std::make_shared<gubbins::remote::PictureFile>();
		file->bytes.assign(250, 'x');
		for (std::uint32_t watch = 1; watch <= WATCHES; ++watch) {
			const std::int64_t number = events.begin(watch, at * SECOND, NO_VALUE, "press " + std::to_string(at));
			events.set_picture(number, { EventPicture::State::COMES, nullptr, {}, 2'000 });
			events.set_picture(number, { EventPicture::State::HERE, file, {} });
		}
	};
	const auto here = [&events] { return std::ranges::count(events.kept(), EventPicture::State::HERE, [](const auto &event) { return event.picture.state; }); };
	for (std::int64_t at = 1; at <= 4; ++at) {
		press(at);
	}
	CHECK(here() == 4 * WATCHES);
	press(5);
	CHECK(here() == 4 * WATCHES);
	CHECK(events.kept().front().picture.state == EventPicture::State::GONE);
	// The record still shows the long frame, so its reason stays too.
	CHECK(events.kept().front().picture.stopped_us == 2'000);
	CHECK(events.kept().back().picture.stopped_us == 2'000);
}

TEST_CASE("the oldest pictures go first, and their events stay") {
	WatchEvents events = events_with(30);
	events.set_limits({ 30, 1 << 20, 1'000 });
	const auto add = [&events](std::int64_t at, std::size_t bytes) {
		auto file = std::make_shared<gubbins::remote::PictureFile>();
		file->bytes.assign(bytes, 'x');
		const std::int64_t number = events.begin(1, at * SECOND, NO_VALUE, "press " + std::to_string(at));
		events.set_picture(number, { EventPicture::State::HERE, std::move(file), {} });
		return number;
	};
	const auto state = [&events](std::int64_t number) { return events.find(number)->picture.state; };
	const std::int64_t first = add(1, 500);
	const std::int64_t second = add(2, 500);
	CHECK(state(first) == EventPicture::State::HERE);
	const std::int64_t third = add(3, 1);
	CHECK(state(first) == EventPicture::State::GONE);
	CHECK(events.find(first)->picture.file == nullptr);
	CHECK(state(second) == EventPicture::State::HERE);
	CHECK(state(third) == EventPicture::State::HERE);
	// The room is enough for these, but there are too many of them.
	const std::int64_t fourth = add(4, 1);
	add(5, 1);
	CHECK(state(second) == EventPicture::State::HERE);
	add(6, 1);
	CHECK(state(second) == EventPicture::State::GONE);
	CHECK(state(fourth) == EventPicture::State::HERE);
	CHECK(events.kept().size() == 6);
	// One that is too large goes alone.
	const std::int64_t large = add(7, 1'001);
	CHECK(state(large) == EventPicture::State::GONE);
	CHECK(state(fourth) == EventPicture::State::HERE);
	// Nobody needs the picture of an event that is gone.
	events.set_picture(99, { EventPicture::State::COMES, nullptr, {} });
	CHECK(events.kept().size() == 7);
}

TEST_CASE("the worst value of a broken budget follows its own figure, and figures are not compared") {
	WatchEvents events = events_with(10);
	const std::int64_t memory = events.begin(1, SECOND, 5e9, {}, false, 1, BrokenBudget{ 0, 4e9, true, SECOND / 2 });
	const std::int64_t rate = events.begin(1, SECOND, 41.0, {}, false, 1, BrokenBudget{ 1, 60.0, false });
	events.go_on(rate, 35.0);
	events.go_on(rate, 50.0);
	CHECK(events.find(rate)->worst == 35.0);
	CHECK(events.tally(1).worst == 0);
	// It went over its budget before the event came.
	CHECK(events.find(memory)->began_usec == SECOND / 2);
	CHECK(events.find(memory)->noted_usec == SECOND);
	events.lose(memory, 2 * SECOND);
	CHECK(events.find(memory)->is_lost);
	CHECK(events.find(memory)->ended_usec == 2 * SECOND);
	CHECK_FALSE(events.find(rate)->is_lost);
}
