// Pins the headset frame logic. The regressions each catches: the library loading at the core level in a project that
// does not measure a headset, or in the editor; a runtime's doubled period taken for the display's interval, which hides
// every late frame at half rate; a prediction's jitter counted as a late frame; a gap over a change of the session's
// state counted as one; a submission given to the wrong frame, or to a frame the ring no longer holds; a frame with
// nothing to show timed from an older frame's begin; and an unfocused frame, or an unknown time, in a mean.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>

#include "modules/xr/logic/frame_log.h"
#include "modules/xr/logic/load_rule.h"
#include "modules/xr/logic/refresh_interval.h"

using namespace gubbins::xr;

namespace {

constexpr std::int64_t NS_90HZ = 11'111'111;

WaitResult focused_at(std::int64_t now_usec, std::int64_t display_ns) {
	WaitResult result;
	result.now_usec = now_usec;
	result.display_ns = display_ns;
	result.period_ns = NS_90HZ;
	result.should_render = true;
	result.focused = true;
	return result;
}

} // namespace

TEST_CASE("the library loads early only for a run that measures a headset") {
	CHECK(loads_early({ .measure = true, .module = true, .openxr = true, .editor = false }));
	CHECK_FALSE(loads_early({}));
	CHECK_FALSE(loads_early({ .measure = false, .module = true, .openxr = true, .editor = false }));
	CHECK_FALSE(loads_early({ .measure = true, .module = false, .openxr = true, .editor = false }));
	CHECK_FALSE(loads_early({ .measure = true, .module = true, .openxr = false, .editor = false }));
	CHECK_FALSE(loads_early({ .measure = true, .module = true, .openxr = true, .editor = true }));
}

TEST_CASE("the refresh rate decides the interval, and the shortest period stands in for it") {
	RefreshInterval interval;
	CHECK(interval.nanoseconds() == 0);
	CHECK_FALSE(interval.offer_period(0));
	CHECK(interval.offer_period(2 * NS_90HZ)); // held to half rate as the session starts
	CHECK(interval.offer_period(NS_90HZ));
	CHECK_FALSE(interval.offer_period(2 * NS_90HZ)); // a doubled period never lengthens it
	CHECK(interval.nanoseconds() == NS_90HZ);
	CHECK(interval.set_rate(120.0));
	CHECK(interval.nanoseconds() == 8'333'333);
	CHECK_FALSE(interval.offer_period(1'000'000)); // the rate outranks any period
	CHECK(interval.nanoseconds() == 8'333'333);
	CHECK_FALSE(interval.set_rate(120.0));
	interval.reset();
	CHECK(interval.nanoseconds() == 0);
	CHECK_FALSE(interval.set_rate(std::nan("")));
	CHECK(interval.rate() == 0.0);
}

TEST_CASE("refreshes with no new frame are counted from one and a half intervals") {
	CHECK(late_refreshes(NS_90HZ, NS_90HZ) == 0);
	CHECK(late_refreshes(NS_90HZ + NS_90HZ / 3, NS_90HZ) == 0); // jitter
	CHECK(late_refreshes(NS_90HZ * 8 / 5, NS_90HZ) == 1);
	CHECK(late_refreshes(2 * NS_90HZ, NS_90HZ) == 1);
	CHECK(late_refreshes(4 * NS_90HZ, NS_90HZ) == 3);
	CHECK(late_refreshes(-NS_90HZ, NS_90HZ) == 0);
	CHECK(late_refreshes(4 * NS_90HZ, 0) == 0); // no interval: not known, so not late
}

TEST_CASE("a late frame is counted once, and never across a break") {
	FrameLog log;
	log.wait_ends(focused_at(1'000, NS_90HZ), NS_90HZ);
	CHECK(log.at(0).late == 0); // the first follows no frame
	log.wait_ends(focused_at(2'000, 4 * NS_90HZ), NS_90HZ);
	CHECK(log.at(1).late == 2);
	log.break_run();
	log.wait_ends(focused_at(3'000, 90 * NS_90HZ), NS_90HZ);
	CHECK(log.at(2).late == 0);
	WaitResult away = focused_at(4'000, 200 * NS_90HZ);
	away.focused = false;
	log.wait_ends(away, NS_90HZ);
	CHECK(log.at(3).late == 0);
	log.wait_ends(focused_at(5'000, 300 * NS_90HZ), NS_90HZ); // the first with the focus again
	CHECK(log.at(4).late == 0);
	const FrameSummary summary = log.summarise(5'000, 1'000'000);
	CHECK(summary.frames == 4);
	CHECK(summary.late_frames == 1);
	CHECK(summary.late_refreshes == 2);
}

TEST_CASE("the means leave out unknown times, unfocused frames and frames before the span") {
	FrameLog log;
	CHECK(log.summarise(0, 1'000'000).frames == 0);
	CHECK(std::isnan(log.summarise(0, 1'000'000).wait_ms));
	log.wait_begins(0);
	log.wait_ends(focused_at(90'000, NS_90HZ), NS_90HZ); // out of the span
	log.wait_begins(1'000'000);
	WaitResult first = focused_at(1'004'000, 2 * NS_90HZ);
	first.display_usec = 1'034'000;
	log.wait_ends(first, NS_90HZ);
	log.wait_ends(focused_at(1'011'000, 3 * NS_90HZ), NS_90HZ); // its call was not seen
	log.wait_begins(1'012'000);
	WaitResult away = focused_at(1'512'000, 4 * NS_90HZ);
	away.focused = false;
	log.wait_ends(away, NS_90HZ);
	const FrameSummary summary = log.summarise(1'512'000, 1'000'000);
	CHECK(summary.frames == 2);
	CHECK(summary.wait_ms == doctest::Approx(4.0));
	CHECK(summary.lead_ms == doctest::Approx(30.0));
	CHECK(summary.period_ms == doctest::Approx(11.111111));
	CHECK(std::isnan(summary.submit_ms));
}

TEST_CASE("a submission reaches its own frame, however late it comes") {
	FrameLog log;
	const std::uint64_t first = log.wait_ends(focused_at(1'000, NS_90HZ), NS_90HZ);
	const std::uint64_t second = log.wait_ends(focused_at(2'000, 2 * NS_90HZ), NS_90HZ);
	log.submitted({ first, 5'000 });
	CHECK(log.at(0).submit_usec == 5'000);
	CHECK(log.at(1).submit_usec == UNKNOWN_USEC);
	log.submitted({ second + 1, 9'000 }); // no such frame yet
	log.submitted({ 0, 9'000 });
	CHECK(log.at(1).submit_usec == UNKNOWN_USEC);
	for (std::size_t index = 0; index < FrameLog::CAPACITY; ++index) {
		log.wait_ends(focused_at(3'000, 3 * NS_90HZ), NS_90HZ);
	}
	log.submitted({ second, 9'000 }); // the ring let it go
	for (std::size_t index = 0; index < log.count(); ++index) {
		CHECK(log.at(index).submit_usec == UNKNOWN_USEC);
	}
	const std::uint64_t last = first + 1 + FrameLog::CAPACITY;
	log.clear();
	log.submitted({ last, 9'000 });
	CHECK(log.wait_ends(focused_at(4'000, 4 * NS_90HZ), NS_90HZ) == last + 1);
	CHECK(log.at(0).submit_usec == UNKNOWN_USEC);
}

TEST_CASE("a frame with nothing to show gives no time, and the next is timed from its own begin") {
	SubmitClock clock;
	clock.begin(50); // no number yet: a frame from before the log was held
	CHECK(clock.end(60).number == 0);
	clock.frame(1);
	clock.begin(100); // no layers: its end is never told
	clock.frame(2);
	CHECK(clock.end(150).number == 0); // frame 2 was not begun
	clock.begin(200);
	const SubmitTime time = clock.end(230);
	CHECK(time.number == 2);
	CHECK(time.usec == 30);
	CHECK(clock.end(240).number == 0);
}

TEST_CASE("the queue keeps the newest times, in order") {
	SubmitQueue queue;
	SubmitTime time;
	CHECK_FALSE(queue.pop(time));
	for (std::uint64_t number = 1; number <= SubmitQueue::ROOM + 2; ++number) {
		queue.push({ number, static_cast<std::int64_t>(number) });
	}
	for (std::uint64_t number = 3; number <= SubmitQueue::ROOM + 2; ++number) {
		REQUIRE(queue.pop(time));
		CHECK(time.number == number);
	}
	CHECK_FALSE(queue.pop(time));
}
