// Pins BoundBy, the judgement behind "Bound by": each of its rules from fed timings, the order they are tried in, its
// 2.5 second window, and the host rows spent inside a part of the frame. Each judgement case of the GDScript judgement
// it ports is here with the same figures, so the two judge alike; the host's memory pressure arrives as its
// shortfalls. The cases of its text (how each verdict is written, from the same figures) are not here: they need the
// engine's strings, so project/tests/check_bound_by.gd holds them, through GubbinsBoundBy. The regression each case
// catches is named on it.
#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

#include "core/logic/bound_by.h"

using gubbins::logic::BoundBy;
using gubbins::logic::BoundByLimits;
using gubbins::logic::BoundCause;
using gubbins::logic::FramePart;

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
/// The frame the budget targets in these cases, in milliseconds: 60 frames a second.
constexpr double TARGET_MS = 1000.0 / 60.0;
/// A 144 Hz display's refresh interval, in milliseconds.
constexpr double VSYNC_144_MS = 1000.0 / 144.0;

/// A judgement fed one sample at time zero of `frame_ms` and its parts.
BoundBy fed(double frame_ms, double physics_ms, double process_ms, double draw_ms, double gpu_ms) {
	BoundBy bound;
	bound.add(0, frame_ms, physics_ms, process_ms, draw_ms, gpu_ms);
	return bound;
}

/// The limits of the target frame, a cap of `cap_ms` and the shortfalls given (none by default).
BoundByLimits limits(double cap_ms = 0.0, std::int64_t system_shortfall = 0, std::int64_t video_shortfall = 0) {
	return BoundByLimits{ TARGET_MS, cap_ms, system_shortfall, video_shortfall };
}

} // namespace

TEST_CASE("a frame held at the cap reads capped though its GPU is busy") {
	// Catches a judgement that blames the GPU (or anything else) for a frame the cap or VSync holds.
	BoundBy bound = fed(7.0, 0.5, 1.0, 1.0, 6.8);
	CHECK(bound.judge(limits(VSYNC_144_MS)) == BoundCause::CAPPED);
	CHECK(bound.judge(limits()) == BoundCause::GPU); // the cap rule alone made it CAPPED
}

TEST_CASE("a frame well over the cap is not the cap's") {
	// Catches a cap that claims a frame well over its interval: 9 ms under a 144 Hz VSync is not held by it.
	BoundBy bound = fed(9.0, 0.5, 6.0, 1.5, 3.0);
	CHECK(bound.judge(limits(VSYNC_144_MS)) == BoundCause::PROCESS);
}

TEST_CASE("memory is the cause only of a frame over its target") {
	// Catches memory blamed for a frame that meets its target, however short the memory.
	BoundBy quick = fed(12.0, 1.0, 8.0, 2.0, 5.0);
	CHECK(quick.judge(limits(0.0, 1, 1)) == BoundCause::PROCESS);
}

TEST_CASE("memory is judged at the host's own pressure edges, the machine's before the card's") {
	// Catches a judgement that disagrees with the host's pressure rule (any shortfall is pressure, none is not), or
	// that tries the card before the machine.
	BoundBy slow = fed(30.0, 1.0, 20.0, 5.0, 10.0);
	CHECK(slow.judge(limits(0.0, 1, 0)) == BoundCause::MEMORY);
	CHECK(slow.judge(limits(0.0, 0, 0)) == BoundCause::PROCESS);
	CHECK(slow.judge(limits(0.0, 0, 1)) == BoundCause::VIDEO_MEMORY);
	CHECK(slow.judge(limits(0.0, 1, 1)) == BoundCause::MEMORY);
	// No target (a host without a frame budget): memory is never the cause.
	CHECK(slow.judge(BoundByLimits{ NOT_MEASURED, 0.0, 1, 1 }) == BoundCause::PROCESS);
}

TEST_CASE("a GPU busy for most of the frame is the limit") {
	// Catches the GPU share read the wrong way round, or at the wrong edge: 90 % is the limit, 80 % is not.
	BoundBy busy = fed(20.0, 2.0, 10.0, 3.0, 18.0);
	CHECK(busy.judge(limits()) == BoundCause::GPU);
	BoundBy lighter = fed(20.0, 2.0, 10.0, 3.0, 16.0);
	CHECK(lighter.judge(limits()) == BoundCause::PROCESS);
}

TEST_CASE("a sample with no GPU reading is left out of the GPU's mean") {
	// Catches a NAN that poisons the sum, or a 0 that halves the mean.
	BoundBy bound = fed(20.0, 2.0, 10.0, 3.0, 18.0);
	bound.add(250'000, 20.0, 2.0, 10.0, 3.0, NOT_MEASURED);
	CHECK(bound.gpu_ms() == doctest::Approx(18.0));
	CHECK(bound.samples() == 2);
	CHECK(bound.judge(limits()) == BoundCause::GPU);
}

TEST_CASE("no GPU reading never blames the GPU") {
	// Catches the GPU blamed where it was never measured, for instance by reading the frame's time the work does not
	// cover as the GPU's.
	BoundBy bound = fed(20.0, 2.0, 3.0, 3.0, NOT_MEASURED);
	CHECK(bound.judge(limits()) == BoundCause::WAITING);
}

TEST_CASE("little work in a long frame is waiting") {
	// Catches a slow frame blamed on the game's work when the main thread mostly waits.
	BoundBy bound = fed(35.9, 1.0, 6.0, 2.0, 4.0);
	CHECK(bound.judge(limits()) == BoundCause::WAITING);
}

TEST_CASE("the largest part of the work is the cause") {
	// Catches the largest part picked wrongly, or a tie broken another way than physics, then draw, then process.
	BoundBy physics = fed(20.0, 12.0, 3.0, 2.0, 4.0);
	CHECK(physics.judge(limits()) == BoundCause::PHYSICS);
	BoundBy draw = fed(20.0, 2.0, 3.0, 12.0, 4.0);
	CHECK(draw.judge(limits()) == BoundCause::DRAW);
	BoundBy process = fed(20.0, 2.0, 12.0, 3.0, 4.0);
	CHECK(process.judge(limits()) == BoundCause::PROCESS);
	BoundBy tied = fed(20.0, 6.0, 6.0, 6.0, 4.0);
	CHECK(tied.judge(limits()) == BoundCause::PHYSICS);
	BoundBy draw_tie = fed(20.0, 2.0, 7.0, 7.0, 4.0);
	CHECK(draw_tie.judge(limits()) == BoundCause::DRAW);
}

TEST_CASE("a host row inside the process step splits it from the game's logic") {
	// The GDScript judgement's streaming case, through the general host row: the process step is the row's once its
	// mean is half the step's. Catches a share at the wrong edge or read against the wrong part.
	const std::array<FramePart, 1> parts{ FramePart::PROCESS };
	BoundBy half;
	half.set_host_parts(parts);
	const std::array<double, 1> slice{ 6.0 };
	half.add(0, 20.0, 2.0, 12.0, 3.0, 4.0, slice);
	CHECK(half.judge(limits()) == BoundCause::HOST);
	CHECK(half.host_row() == 0);
	CHECK(half.host_ms(0) == doctest::Approx(6.0));

	BoundBy less;
	less.set_host_parts(parts);
	const std::array<double, 1> smaller{ 5.9 };
	less.add(0, 20.0, 2.0, 12.0, 3.0, 4.0, smaller);
	CHECK(less.judge(limits()) == BoundCause::PROCESS);
	CHECK(less.host_row() == BoundBy::NO_HOST_ROW);
}

TEST_CASE("a host row names only the part it is spent inside, and the largest row wins") {
	// Catches a row blamed while another part is the largest, a row with no part (NONE) ever named, a row never
	// measured counted as 0 against the share, and two rows of one part where the smaller one is named.
	const std::array<FramePart, 4> parts{ FramePart::PROCESS, FramePart::PHYSICS, FramePart::NONE, FramePart::PHYSICS };
	BoundBy bound;
	bound.set_host_parts(parts);
	// Physics is the largest part: the process row, however large, is not its cost.
	const std::array<double, 4> values{ 9.0, 6.5, 20.0, 7.0 };
	bound.add(0, 20.0, 12.0, 3.0, 2.0, 4.0, values);
	CHECK(bound.judge(limits()) == BoundCause::HOST);
	CHECK(bound.host_row() == 3);

	BoundBy unmeasured;
	unmeasured.set_host_parts(parts);
	const std::array<double, 4> none{ NOT_MEASURED, NOT_MEASURED, NOT_MEASURED, NOT_MEASURED };
	unmeasured.add(0, 20.0, 12.0, 3.0, 2.0, 4.0, none);
	CHECK(unmeasured.judge(limits()) == BoundCause::PHYSICS);
	// A judgement that names no row clears the last one named.
	CHECK(bound.judge(limits(VSYNC_144_MS * 4.0)) == BoundCause::CAPPED);
	CHECK(bound.host_row() == BoundBy::NO_HOST_ROW);
}

TEST_CASE("each host row's mean is over the samples that measured it") {
	// Catches a host row whose unmeasured samples count as 0 and halve its mean, as the GPU's would.
	const std::array<FramePart, 1> parts{ FramePart::DRAW };
	BoundBy bound;
	bound.set_host_parts(parts);
	const std::array<double, 1> measured{ 8.0 };
	const std::array<double, 1> unmeasured{ NOT_MEASURED };
	bound.add(0, 20.0, 1.0, 2.0, 12.0, 4.0, measured);
	bound.add(250'000, 20.0, 1.0, 2.0, 12.0, 4.0, unmeasured);
	bound.add(500'000, 20.0, 1.0, 2.0, 12.0, 4.0); // fewer values than rows: the row is unmeasured
	CHECK(bound.host_ms(0) == doctest::Approx(8.0));
	CHECK(bound.judge(limits()) == BoundCause::HOST);
}

TEST_CASE("the window closes two and a half seconds after its first sample") {
	// Catches a window of the wrong length, or one opened at construction rather than at the first sample.
	BoundBy bound;
	CHECK_FALSE(bound.is_due(10'000'000));
	const std::int64_t first = 1'000'000;
	bound.add(first, 16.0, 1.0, 8.0, 2.0, 6.0);
	bound.add(first + 250'000, 16.0, 1.0, 8.0, 2.0, 6.0);
	CHECK_FALSE(bound.is_due(first + 2'400'000));
	CHECK(bound.is_due(first + 2'500'000));
}

TEST_CASE("restart forgets the samples and closes the window") {
	// Catches a restart that keeps the old window's samples, its host rows or its opening.
	const std::array<FramePart, 1> parts{ FramePart::PHYSICS };
	BoundBy bound;
	bound.set_host_parts(parts);
	const std::array<double, 1> row{ 11.0 };
	bound.add(0, 20.0, 12.0, 3.0, 2.0, 4.0, row);
	bound.restart();
	CHECK_FALSE(bound.is_due(10'000'000));
	CHECK(bound.judge(limits()) == BoundCause::NONE);
	CHECK(bound.host_ms(0) == 0.0);
	bound.add(20'000'000, 20.0, 2.0, 3.0, 12.0, 4.0);
	CHECK_FALSE(bound.is_due(20'000'000 + 2'400'000));
	CHECK(bound.judge(limits()) == BoundCause::DRAW);
}

TEST_CASE("the window's means are the totals over the count") {
	// Catches a judgement of the last sample alone: three samples whose mean is the GPU's, though the last is not.
	BoundBy bound;
	bound.add(0, 20.0, 2.0, 3.0, 2.0, 19.0);
	bound.add(250'000, 20.0, 2.0, 3.0, 2.0, 19.0);
	bound.add(500'000, 20.0, 2.0, 12.0, 2.0, 15.0);
	CHECK(bound.frame_ms() == doctest::Approx(20.0));
	CHECK(bound.process_ms() == doctest::Approx(6.0));
	CHECK(bound.gpu_ms() == doctest::Approx(53.0 / 3.0));
	CHECK(bound.judge(limits()) == BoundCause::GPU);
}
