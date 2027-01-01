#include <doctest/doctest.h>

#include <chrono>
#include <limits>
#include <string>
#include <string_view>
#include <thread>

#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/moment.h"

using namespace gubbins::remote;
using Clock = std::chrono::steady_clock;

namespace {

constexpr std::int64_t SECOND = 1'000'000;

LogEntry message(LogKind kind, std::string text) {
	LogEntry entry;
	entry.kind = kind;
	entry.text = std::move(text);
	return entry;
}

/// A time that no message has, because the clock went on before and after it.
Clock::time_point gap() {
	std::this_thread::sleep_for(std::chrono::milliseconds(2));
	const Clock::time_point time = Clock::now();
	std::this_thread::sleep_for(std::chrono::milliseconds(2));
	return time;
}

/// Each of `parts` stands in `text`, in this order.
bool in_order(const std::string &text, std::initializer_list<const char *> parts) {
	CAPTURE(text);
	std::size_t from = 0;
	for (const char *part : parts) {
		from = text.find(part, from);
		if (from == std::string::npos) {
			return false;
		}
		from += std::string_view(part).size();
	}
	return true;
}

/// The 30 s before `now_usec`, with an event of a watch that fell 5 s ago and ended 4 s later.
MomentTold told_at(std::int64_t now_usec) {
	MomentTold told;
	told.now_usec = told.to_usec = now_usec;
	told.from_usec = now_usec - 30 * SECOND;
	told.watch.id = 1;
	told.watch.name = "low_hp";
	told.watch.columns = { { "value.hp", gubbins::logic::ValueUnit::NONE, 1 } };
	told.watch.records_long_frames = true;
	told.watch.long_frames_since_usec = SECOND;
	told.watches.push_back(told.watch);
	WatchEvent event;
	event.number = 3;
	event.watch = 1;
	event.began_usec = now_usec - 5 * SECOND;
	event.ended_usec = now_usec - SECOND;
	event.worst = 2.0;
	told.events.push_back(event);
	return told;
}

} // namespace

TEST_CASE("a span of the log has only its own messages, and an equal one counts by its last time") {
	LogRing ring;
	ring.add(message(LogKind::OUTPUT, "early"));
	ring.add(message(LogKind::WARNING, "again"));
	const Clock::time_point from = gap();
	ring.add(message(LogKind::WARNING, "again"));
	ring.add(message(LogKind::OUTPUT, "inside"));
	const Clock::time_point to = gap();
	ring.add(message(LogKind::OUTPUT, "late"));

	const LogSpan span = ring.between(from, to, 10);
	REQUIRE(span.entries.size() == 2);
	CHECK(span.entries[0].text == "again");
	CHECK(span.entries[0].count() == 2);
	CHECK(span.entries[0].came_first < from);
	CHECK(span.entries[1].text == "inside");
	CHECK(span.left_out == 0);
	CHECK(span.lost == 0);
}

TEST_CASE("a span without room keeps the errors, then the newest, in the order of time") {
	LogRing ring;
	const Clock::time_point from = gap();
	ring.add(message(LogKind::SCRIPT_ERROR, "broke"));
	for (int index = 0; index < 5; ++index) {
		ring.add(message(LogKind::OUTPUT, "line " + std::to_string(index)));
	}
	ring.add(message(LogKind::WARNING, "careful"));
	const LogSpan span = ring.between(from, Clock::now(), 3);
	REQUIRE(span.entries.size() == 3);
	CHECK(span.entries[0].text == "broke");
	CHECK(span.entries[1].text == "line 4");
	CHECK(span.entries[2].text == "careful");
	CHECK(span.left_out == 4);
}

TEST_CASE("a span tells how many of its messages the ring let go of") {
	LogRing ring;
	const Clock::time_point before = gap();
	// Each pair is one entry, so the ring lets go of ten entries with twenty messages.
	for (std::size_t index = 0; index < LogRing::MOST_ENTRIES + 10; ++index) {
		ring.add(message(LogKind::OUTPUT, std::to_string(index)));
		ring.add(message(LogKind::OUTPUT, std::to_string(index)));
	}
	CHECK(ring.between(before, Clock::now(), 1).lost == 20);
	// A span counts in whole seconds, so this one begins two later.
	std::this_thread::sleep_for(std::chrono::milliseconds(2'050));
	const Clock::time_point after = gap();
	CHECK(ring.between(after, Clock::now(), 1).lost == 0);
	ring.add(message(LogKind::OUTPUT, "pushes one pair out"));
	CHECK(ring.between(before, Clock::now(), 1).lost == 22);
	CHECK(ring.between(before - std::chrono::hours(1), before - std::chrono::seconds(2), 1).lost == 0);
}

TEST_CASE("the longest frames of a span stay, in the order in which they came") {
	LongFrames frames;
	for (int index = 0; index < 5; ++index) {
		frames.add({ 0, index * SECOND, index == 1 ? 90.0 : 20.0 + index, true, "part" });
	}
	const LongFrameSpan span = frames.between(SECOND, 4 * SECOND, 0.0, 2);
	REQUIRE(span.frames.size() == 2);
	CHECK(span.frames[0].at_usec == SECOND);
	CHECK(span.frames[1].at_usec == 4 * SECOND);
	CHECK(span.left_out == 2);
	CHECK_FALSE(span.has_lost);
	for (std::size_t index = 0; index < LongFrames::MOST_KEPT; ++index) {
		frames.add({ 0, 10 * SECOND, 50.0, true, "part" });
	}
	CHECK(frames.between(4 * SECOND, 20 * SECOND, 0.0, 2).has_lost);
	CHECK_FALSE(frames.between(5 * SECOND, 20 * SECOND, 0.0, 2).has_lost);
}

TEST_CASE("a moment puts messages, long frames and events into one list by time") {
	const Clock::time_point now = Clock::now();
	LogSpan span;
	span.entries.push_back(message(LogKind::SCRIPT_ERROR, "no such door"));
	span.entries[0].first = 7;
	span.entries[0].last = 9;
	span.entries[0].came_first = now - std::chrono::seconds(12);
	span.entries[0].came_last = now - std::chrono::seconds(4);
	MomentTold told = told_at(100 * SECOND);
	told.now = now;
	told.long_frames.frames.push_back({ 1, 97 * SECOND, 48.0, true, "largest part scripts" });
	Moment moment(100 * SECOND, "now");
	moment.add_messages(span, told);
	moment.add_told(told);
	const std::string text = moment.text().text;
	CHECK(in_order(text, { "Time from now in s:", "\n-5.00 event #3 of low_hp began, worst value.hp 2.0", "\n-4.00 script error #9, 3 times since -12.00: ", "no such door", "\n-3.00 long frame 48.0 ms: ", "largest part scripts", "\n-1.00 event #3 of low_hp ended" }));
	CHECK_FALSE(in_order(text, { "not recorded" }));
	CHECK_FALSE(in_order(text, { "known only from" }));
}

TEST_CASE("a moment says what it does not know") {
	MomentTold told;
	LogSpan span;
	span.left_out = 12;
	span.lost = 345;
	Moment nothing(0, "now");
	nothing.add_messages(span, told);
	nothing.add_told(told);
	const std::string text = nothing.text().text;
	CHECK(in_order(text, { "No message, long frame or event is known" }));
	CHECK(in_order(text, { "12 more messages" }));
	CHECK(in_order(text, { "About 345 older messages" }));
	CHECK(in_order(text, { "Long frames were not recorded" }));

	told = told_at(100 * SECOND);
	told.watch.long_frames_since_usec = 90 * SECOND;
	told.watch.ended_usec = 98 * SECOND;
	Moment late(100 * SECOND, "now");
	late.add_told(told);
	CHECK(in_order(late.text().text, { "known only from -10.00, after the watch low_hp began", "known only until -2.00, when the watch low_hp ended" }));

	told.watch.long_frames_since_usec = 0;
	told.watches[0].tally.held_back = 400;
	told.watches[0].tally.dropped = 12;
	Moment early(100 * SECOND, "now");
	early.add_told(told);
	CHECK(in_order(early.text().text, { "Long frames are not known for this time", "low_hp did not keep 412 of its events" }));
	// One sentence says that none is known, so no other says until when they are.
	CHECK_FALSE(in_order(early.text().text, { "known only until" }));

	told.watches[0].began_usec = 101 * SECOND;
	Moment before_it(100 * SECOND, "now");
	before_it.add_told(told);
	CHECK_FALSE(in_order(before_it.text().text, { "did not keep" }));
}

TEST_CASE("the time before now takes the messages of the ring, and tells of those that went") {
	LogRing ring;
	for (std::size_t index = 0; index < LogRing::MOST_ENTRIES + 3; ++index) {
		ring.add(message(LogKind::OUTPUT, std::to_string(index)));
	}
	ring.add(message(LogKind::SCRIPT_ERROR, "broke"));
	MomentTold told = told_at(100 * SECOND);
	told.now = Clock::now();
	const std::string text = before_text(told, ring).text;
	CHECK(in_order(text, { "The watch has no rows yet.", "event #3 of low_hp began", "script error #2004: ", "broke" }));
	CHECK(in_order(text, { "1960 more messages are not shown" }));
	CHECK(in_order(text, { "About 4 older messages of this time went" }));
}

TEST_CASE("a message that still repeats after a span is in it") {
	LogRing ring;
	const Clock::time_point from = gap();
	ring.add(message(LogKind::SCRIPT_ERROR, "again and again"));
	const Clock::time_point to = gap();
	ring.add(message(LogKind::SCRIPT_ERROR, "again and again"));
	ring.add(message(LogKind::OUTPUT, "late"));
	const LogSpan span = ring.between(from, to, 10);
	REQUIRE(span.entries.size() == 1);
	CHECK(span.entries[0].text == "again and again");

	LogSpan long_ago;
	const Clock::time_point now = Clock::now();
	long_ago.entries.push_back(message(LogKind::SCRIPT_ERROR, "each frame"));
	long_ago.entries[0].first = 5;
	long_ago.entries[0].last = 1'204;
	long_ago.entries[0].came_first = now - std::chrono::seconds(20);
	long_ago.entries[0].came_last = now;
	MomentTold told = told_at(100 * SECOND);
	told.now = now;
	told.to_usec = 85 * SECOND;
	Moment moment(80 * SECOND, "its begin");
	moment.add_messages(long_ago, told);
	CHECK(in_order(moment.text().text, { "\n0.00 script error #5, 1200 times from 0.00 to 20.00: ", "each frame" }));
}

TEST_CASE("what came before and after a span is not put at a time in it") {
	const Clock::time_point now = Clock::now();
	LogSpan span;
	span.entries.push_back(message(LogKind::OUTPUT, "tick"));
	span.entries[0].first = 5;
	span.entries[0].last = 9;
	span.entries[0].came_first = now - std::chrono::seconds(60);
	span.entries[0].came_last = now;
	MomentTold told = told_at(100 * SECOND);
	told.now = now;
	told.to_usec = 85 * SECOND;
	told.watches[0].on = WatchOn::LOG;
	told.events[0].text = "Save failed";
	told.events[0].worst = std::numeric_limits<double>::quiet_NaN();
	told.events[0].began_usec = 40 * SECOND;
	told.events[0].ended_usec = 99 * SECOND;
	told.events[0].count = 3;
	const auto list = [&] {
		Moment moment(80 * SECOND, "its begin");
		moment.add_messages(span, told);
		moment.add_told(told);
		return moment.text().text;
	};
	CHECK(in_order(list(), { "No message, long frame or event is known", "Perhaps also in this time", "output #5, 5 times from -40.00 to 20.00: ", "tick", "event #3 of low_hp, 3 times from -40.00 to 19.00: ", "Save failed" }));
	// Of two, both times are known.
	span.entries[0].last = 6;
	told.events[0].count = 2;
	CHECK_FALSE(in_order(list(), { "Perhaps" }));
}

TEST_CASE("the frame that is still recorded takes part in the choice of the longest") {
	LongFrames frames;
	for (int index = 0; index < 3; ++index) {
		frames.add({ 0, index * SECOND, 50.0 + index, true, "part" });
	}
	const LongFrameSpan span = frames.between(0, 9 * SECOND, 0.0, 2, LongFrame{ 0, 5 * SECOND, 20.0, true, "open" });
	REQUIRE(span.frames.size() == 2);
	CHECK(span.frames[1].text == "part");
	CHECK(span.left_out == 2);
	CHECK(frames.between(0, 9 * SECOND, 0.0, 2, LongFrame{ 0, 5 * SECOND, 90.0, true, "open" }).frames[1].text == "open");
}

TEST_CASE("a condition that was true all the time is in the list, and one that ended with its watch long ago is not") {
	MomentTold told = told_at(100 * SECOND);
	told.events[0].began_usec = 40 * SECOND;
	told.events[0].ended_usec = WatchEvent::STILL_OPEN;
	Moment all(100 * SECOND, "now");
	all.add_told(told);
	CHECK(in_order(all.text().text, { "\n-30.00 event #3 of low_hp is true since -60.00, worst value.hp 2.0" }));

	told.watches[0].ended_usec = 90 * SECOND;
	Moment ended(100 * SECOND, "now");
	ended.add_told(told);
	CHECK(in_order(ended.text().text, { "is true since -60.00", "\n-10.00 event #3 of low_hp was still true as the watch ended" }));

	told.watches[0].ended_usec = 60 * SECOND;
	Moment old(100 * SECOND, "now");
	old.add_told(told);
	CHECK_FALSE(in_order(old.text().text, { "event #3" }));
}

TEST_CASE("an event of the log has its text only where its message is not in the list") {
	MomentTold told = told_at(100 * SECOND);
	told.now = Clock::now();
	told.watches[0].on = WatchOn::LOG;
	told.events[0].text = "Save failed";
	told.events[0].worst = std::numeric_limits<double>::quiet_NaN();
	Moment alone(100 * SECOND, "now");
	alone.add_told(told);
	CHECK(in_order(alone.text().text, { "-5.00 event #3 of low_hp: ", "Save failed" }));

	LogSpan span;
	span.entries.push_back(message(LogKind::OUTPUT, "Save failed"));
	span.entries[0].came_first = span.entries[0].came_last = told.now - std::chrono::seconds(5);
	Moment both(100 * SECOND, "now");
	both.add_messages(span, told);
	both.add_told(told);
	CHECK(in_order(both.text().text, { "Save failed", "-5.00 event #3 of low_hp\n" }));
	CHECK_FALSE(in_order(both.text().text, { "Save failed", "Save failed" }));

	// A longer message is another one, unless the event was cut.
	span.entries[0].text = "Save failed: the disk is full";
	Moment other(100 * SECOND, "now");
	other.add_messages(span, told);
	other.add_told(told);
	CHECK(in_order(other.text().text, { "the disk is full", "-5.00 event #3 of low_hp: ", "Save failed" }));
	told.events[0].is_cut = true;
	Moment cut(100 * SECOND, "now");
	cut.add_messages(span, told);
	cut.add_told(told);
	CHECK(in_order(cut.text().text, { "-5.00 event #3 of low_hp\n" }));
}

TEST_CASE("a watch gets only the frames that are long for it") {
	LongFrames frames;
	// Another watch asked for each frame over 5 ms.
	frames.add({ 0, SECOND, 16.0, false, "part" });
	frames.add({ 0, 2 * SECOND, 48.0, true, "part" });
	CHECK(frames.between(0, 3 * SECOND, 0.0, 16).frames.size() == 1);
	CHECK(frames.between(0, 3 * SECOND, 5.0, 16).frames.size() == 2);
	CHECK(frames.between(0, 3 * SECOND, 60.0, 16).frames.empty());
}
