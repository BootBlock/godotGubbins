#include <doctest/doctest.h>

#include <chrono>
#include <string>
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
	}
	return true;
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
	CHECK_FALSE(span.has_lost);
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

TEST_CASE("a span tells that the ring let go of some of its messages") {
	LogRing ring;
	const Clock::time_point before = gap();
	for (std::size_t index = 0; index <= LogRing::MOST_ENTRIES; ++index) {
		ring.add(message(LogKind::OUTPUT, std::to_string(index)));
	}
	const Clock::time_point after = gap();
	CHECK(ring.between(before, Clock::now(), 1).has_lost);
	CHECK_FALSE(ring.between(after, Clock::now(), 1).has_lost);
}

TEST_CASE("a moment puts messages, long frames and events into one list by time") {
	const Clock::time_point now = Clock::now();
	LogSpan span;
	span.entries.push_back(message(LogKind::SCRIPT_ERROR, "no such door"));
	span.entries[0].first = 7;
	span.entries[0].last = 9;
	span.entries[0].came_first = now - std::chrono::seconds(12);
	span.entries[0].came_last = now - std::chrono::seconds(4);
	Moment moment(100 * SECOND, "now");
	moment.add(97 * SECOND, "long frame 48.0 ms");
	moment.add(95 * SECOND, "event #3 of low_hp");
	moment.add_messages(span, now, 100 * SECOND);
	const std::string text = moment.text().text;
	CHECK(in_order(text, { "Time from now in s:", "\n-5.00 event #3 of low_hp", "\n-4.00 script error #9, 3 times since -12.00: ", "no such door", "\n-3.00 long frame 48.0 ms" }));
	CHECK_FALSE(in_order(text, { "not recorded" }));
}

TEST_CASE("a moment says what it does not know") {
	Moment moment(0, "now");
	moment.without_long_frames();
	LogSpan span;
	span.left_out = 12;
	span.has_lost = true;
	moment.add_messages(span, Clock::now(), 0);
	CHECK(in_order(moment.text().text, { "No message, long frame or event is known", "12 more messages", "are gone", "Long frames were not recorded" }));
}
