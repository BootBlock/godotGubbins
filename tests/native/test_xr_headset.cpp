// Pins the headset's state, its figures and their reasons. The regressions each catches: frames recorded while no reader
// holds the headset; a budget taken from a session that ended, or its change told at every frame; a runtime with no
// refresh rate whose interval is never found, or searched for ever; a figure that shows a number where it knows none, or
// the wrong reason; submissions lost between two readings; an old hold's frames in a new hold's figures; and foveation
// said to apply where the engine drops it.
#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "modules/xr/logic/foveation.h"
#include "modules/xr/logic/headset.h"

using namespace gubbins::xr;

namespace {

constexpr std::int64_t NS_90HZ = 11'111'111;

/// Gives `headset` the frame `index` of a steady 90 Hz, which waited 2 ms.
std::uint64_t give_frame(Headset &headset, std::int64_t index, bool with_clock = true) {
	const std::int64_t now = 1'000'000 + index * NS_90HZ / 1'000;
	headset.wait_begins(now - 2'000);
	WaitResult result;
	result.now_usec = now;
	result.display_ns = 5'000'000'000 + index * NS_90HZ;
	result.display_usec = with_clock ? now + 20'000 : UNKNOWN_USEC;
	result.period_ns = NS_90HZ;
	result.should_render = true;
	return headset.wait_ends(result);
}

std::int64_t time_of(std::int64_t index) {
	return 1'000'000 + index * NS_90HZ / 1'000;
}

void start(Headset &headset, double hertz) {
	headset.set_load(LoadState::MEASURES);
	headset.set_clock(true);
	headset.session(SessionState::FOCUSED, hertz);
}

} // namespace

TEST_CASE("a run that measures no headset says which switch is off") {
	CHECK(load_state({ .measure = true, .module = false, .openxr = true }) == LoadState::MODULE_OFF);
	CHECK(load_state({ .measure = false, .openxr = true }) == LoadState::MEASURE_OFF);
	CHECK(load_state({ .measure = true, .openxr = true, .editor = true }) == LoadState::EDITOR);
	CHECK(load_state({ .measure = true, .openxr = false }) == LoadState::OPENXR_OFF);
	CHECK(load_state({ .measure = true, .openxr = true }) == LoadState::MEASURES);
	Headset headset;
	headset.set_load(LoadState::OPENXR_OFF);
	for (std::size_t figure = 0; figure < FIGURE_COUNT; ++figure) {
		const Reading reading = headset.read(static_cast<FigureId>(figure), {});
		CHECK(std::isnan(reading.value));
		CHECK(reading.reason == Reason::OPENXR_OFF);
	}
	for (std::size_t reason = 1; reason < REASON_COUNT; ++reason) {
		CHECK_FALSE(reason_key(static_cast<Reason>(reason)).empty());
	}
}

TEST_CASE("nothing is recorded, and no frame read, while no reader holds the headset") {
	Headset headset;
	start(headset, 90.0);
	CHECK_FALSE(headset.reads_frames());
	CHECK(give_frame(headset, 0) == 0);
	CHECK(headset.log().count() == 0);
	headset.hold();
	headset.hold();
	CHECK(headset.reads_frames());
	CHECK(give_frame(headset, 1) != 0);
	headset.release();
	CHECK(headset.held());
	headset.release();
	CHECK_FALSE(headset.held());
	// A new hold starts from nothing.
	headset.hold();
	CHECK(headset.log().count() == 0);
	CHECK(headset.read(FigureId::WAIT, headset.summarise(time_of(1))).reason == Reason::NOT_READ_YET);
}

TEST_CASE("the interval is told once, and ends with the session") {
	Headset headset;
	start(headset, 90.0);
	CHECK(headset.interval_ms() == doctest::Approx(11.111).epsilon(0.001));
	CHECK(headset.take_interval_change());
	CHECK_FALSE(headset.take_interval_change());
	headset.session(SessionState::VISIBLE, 90.0);
	CHECK_FALSE(headset.take_interval_change());
	headset.rate(120.0);
	CHECK(headset.take_interval_change());
	headset.session(SessionState::STOPPING, 0.0);
	CHECK(headset.interval_ms() == 0.0);
	CHECK(headset.take_interval_change());
}

TEST_CASE("a runtime with no refresh rate gives the interval from its first focused frames, then rests") {
	Headset headset;
	start(headset, 0.0);
	CHECK(headset.reads_frames());
	CHECK(headset.interval_ms() == 0.0);
	for (std::int64_t frame = 0; frame < Headset::SETTLING_FRAMES; ++frame) {
		CHECK(headset.reads_frames());
		CHECK(give_frame(headset, frame) == 0);
	}
	CHECK_FALSE(headset.reads_frames());
	CHECK(headset.interval_ms() == doctest::Approx(11.111).epsilon(0.001));
	CHECK(headset.read(FigureId::REFRESH, {}).reason == Reason::NO_REFRESH_RATE);
	CHECK(headset.read(FigureId::INTERVAL, {}).available());
}

TEST_CASE("each figure has its value, or its own reason for none") {
	Headset headset;
	headset.set_load(LoadState::MEASURES);
	CHECK(headset.read(FigureId::INTERVAL, {}).reason == Reason::NO_SESSION);
	start(headset, 90.0);
	headset.hold();
	for (std::int64_t frame = 0; frame < 10; ++frame) {
		give_frame(headset, frame);
	}
	FrameSummary summary = headset.summarise(time_of(9));
	CHECK(headset.read(FigureId::WAIT, summary).value == doctest::Approx(2.0));
	CHECK(headset.read(FigureId::LEAD, summary).value == doctest::Approx(20.0));
	CHECK(headset.read(FigureId::PERIOD, summary).value == doctest::Approx(11.111).epsilon(0.001));
	CHECK(headset.read(FigureId::REFRESH, summary).value == doctest::Approx(90.0));
	CHECK(headset.read(FigureId::LATE_FRAMES, summary).value == 0.0);
	CHECK(headset.read(FigureId::SHOULD_RENDER, summary).value == 1.0);
	CHECK(headset.read(FigureId::RENDER_SUBMIT, summary).reason == Reason::NOTHING_SUBMITTED);
	const std::uint64_t number = give_frame(headset, 13); // three refreshes with no new frame
	headset.submits().push({ number, 3'000 });
	summary = headset.summarise(time_of(13));
	CHECK(headset.read(FigureId::RENDER_SUBMIT, summary).value == doctest::Approx(3.0));
	CHECK(headset.read(FigureId::LATE_FRAMES, summary).value == 1.0);
	CHECK(headset.read(FigureId::LATE_REFRESHES, summary).value == 3.0);
	headset.session(SessionState::VISIBLE, 90.0);
	CHECK(headset.read(FigureId::WAIT, summary).reason == Reason::NOT_FOCUSED);
	CHECK(headset.read(FigureId::REFRESH, summary).available());
}

TEST_CASE("every submission of a second counts, however seldom the figures are read") {
	Headset headset;
	start(headset, 90.0);
	headset.hold();
	constexpr std::int64_t FRAMES = 60;
	static_assert(FRAMES > static_cast<std::int64_t>(SubmitQueue::ROOM));
	for (std::int64_t frame = 0; frame < FRAMES; ++frame) {
		// The first half is slow: a mean of the newest frames alone would hide it.
		headset.submits().push({ give_frame(headset, frame), frame < FRAMES / 2 ? 20'000 : 4'000 });
	}
	const FrameSummary summary = headset.summarise(time_of(FRAMES - 1));
	CHECK(headset.read(FigureId::RENDER_SUBMIT, summary).value == doctest::Approx(12.0));
}

TEST_CASE("a runtime that converts no times gives no lead") {
	Headset headset;
	start(headset, 90.0);
	headset.set_clock(false);
	headset.hold();
	give_frame(headset, 0, false);
	CHECK(headset.read(FigureId::LEAD, headset.summarise(time_of(0))).reason == Reason::NO_CLOCK);
}

TEST_CASE("foveation applies only where the engine keeps it") {
	CHECK(foveation_of({}) == Foveation::NOT_ASKED);
	CHECK(foveation_of({ .level = 2 }) == Foveation::RUNTIME_WITHOUT);
	CHECK(foveation_of({ .level = 2, .viewport = true }) == Foveation::ENGINE_PATTERN);
	CHECK(foveation_of({ .level = 2, .runtime = true }) == Foveation::VIEWPORT_OFF);
	CHECK(foveation_of({ .level = 2, .runtime = true, .viewport = true, .forward_plus = true }) == Foveation::FORWARD_PLUS);
	CHECK(foveation_of({ .level = 2, .runtime = true, .viewport = true }) == Foveation::APPLIED);
}

TEST_CASE("foveation follows what each renderer can take") {
	constexpr FoveationDriver OPENGL = FoveationDriver::OPENGL;
	constexpr FoveationDriver OTHER = FoveationDriver::OTHER;
	// OpenGL needs no viewport setting, and has no pattern of Godot's to fall back on.
	CHECK(foveation_of({ .level = 2, .runtime = true, .driver = OPENGL }) == Foveation::APPLIED);
	CHECK(foveation_of({ .level = 2, .viewport = true, .driver = OPENGL }) == Foveation::RUNTIME_WITHOUT);
	// Direct3D 12 never takes the runtime's, whatever the runtime offers.
	CHECK(foveation_of({ .level = 2, .runtime = true, .driver = OTHER }) == Foveation::RUNTIME_WITHOUT);
	CHECK(foveation_of({ .level = 2, .runtime = true, .viewport = true, .driver = OTHER }) == Foveation::ENGINE_PATTERN);
}
