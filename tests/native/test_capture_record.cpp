// Pins CaptureRecord, what a capture keeps. The regressions each catches: a capture that grows past its most frames or
// spans, or goes on recording once full rather than ending itself and saying why; a frame kept with only some of its
// spans when they overflow; a frame's spans placed in another frame's range; the counters of a frame read from
// another's; the threads its spans ran on not marked; an origin later than a span that started before the first frame
// (a negative time in the export); and a restart that keeps a frame, a span or a thread of the record before it.
#include <doctest/doctest.h>

#include <array>
#include <vector>

#include "modules/capture/logic/capture_record.h"

using gubbins::capture::CaptureEnd;
using gubbins::capture::CaptureRecord;
using gubbins::capture::ScopeSpan;
using gubbins::logic::FrameMarks;
using gubbins::logic::FrameParts;

namespace {

ScopeSpan span_at(std::int64_t start, std::int64_t end, gubbins::capture::ScopeId id = 0) {
	ScopeSpan span;
	span.start_usec = start;
	span.end_usec = end;
	span.id = id;
	return span;
}

FrameParts frame_of(double frame_ms) {
	FrameParts parts;
	parts.frame_ms = frame_ms;
	return parts;
}

FrameMarks marks_at(std::int64_t start, std::int64_t end) {
	FrameMarks marks;
	marks.start_usec = start;
	marks.end_usec = end;
	return marks;
}

} // namespace

TEST_CASE("each frame keeps its own spans and counters") {
	CaptureRecord record(10, 10, 2);
	record.add_span(span_at(10, 20, 1), 0);
	record.add_span(span_at(12, 18, 2), 3);
	const std::array<double, 2> first{ 5.0, 6.0 };
	REQUIRE(record.add_frame(frame_of(16.0), marks_at(0, 16'000), first));
	record.add_span(span_at(16'100, 16'200, 1), 0);
	const std::array<double, 2> second{ 7.0, 8.0 };
	REQUIRE(record.add_frame(frame_of(17.0), marks_at(16'000, 33'000), second));

	REQUIRE(record.frames().size() == 2);
	CHECK(record.spans_of(record.frames()[0]).size() == 2);
	REQUIRE(record.spans_of(record.frames()[1]).size() == 1);
	CHECK(record.spans_of(record.frames()[1])[0].span.start_usec == 16'100);
	CHECK(record.counters_of(0)[1] == 6.0);
	CHECK(record.counters_of(1)[0] == 7.0);
	CHECK(record.threads() == ((1u << 0) | (1u << 3)));
	CHECK(record.ended() == CaptureEnd::RECORDING);
	CHECK(record.scope_ids() == std::vector<gubbins::capture::ScopeId>{ 1, 2 });
}

TEST_CASE("the record ends itself when its frames are full, the last frame kept") {
	CaptureRecord record(2, 10, 0);
	CHECK(record.add_frame(frame_of(0.0), marks_at(0, 1), {}));
	CHECK_FALSE(record.add_frame(frame_of(0.0), marks_at(1, 2), {}));
	CHECK(record.ended() == CaptureEnd::FRAMES_FULL);
	CHECK(record.frames().size() == 2);
	CHECK_FALSE(record.add_span(span_at(2, 3), 0)); // nothing more is taken
	CHECK_FALSE(record.add_frame(frame_of(0.0), marks_at(2, 3), {}));
	CHECK(record.frames().size() == 2);
	CHECK(record.spans().empty());
}

TEST_CASE("a frame whose spans overflow is not kept, and the record ends saying so") {
	CaptureRecord record(10, 3, 0);
	record.add_span(span_at(0, 1), 0);
	REQUIRE(record.add_frame(frame_of(0.0), marks_at(0, 10), {}));
	CHECK(record.add_span(span_at(11, 12), 0));
	CHECK(record.add_span(span_at(12, 13), 0));
	CHECK_FALSE(record.add_span(span_at(13, 14), 0)); // the fourth does not fit
	CHECK_FALSE(record.add_frame(frame_of(0.0), marks_at(10, 20), {}));
	CHECK(record.ended() == CaptureEnd::SPANS_FULL);
	CHECK(record.frames().size() == 1);
	CHECK(record.spans().size() == 1); // the dropped frame's spans go with it
}

TEST_CASE("an asked end keeps whole frames only, and the first end stands") {
	CaptureRecord record(10, 10, 0);
	REQUIRE(record.add_frame(frame_of(0.0), marks_at(0, 10), {}));
	record.add_span(span_at(11, 12), 0);
	record.end(CaptureEnd::ASKED);
	CHECK(record.ended() == CaptureEnd::ASKED);
	CHECK(record.spans().empty());
	record.end(CaptureEnd::FRAMES_FULL);
	CHECK(record.ended() == CaptureEnd::ASKED);
}

TEST_CASE("the sizes are at least one, and the origin is the earliest time held") {
	CaptureRecord record(0, 0, 0);
	CHECK(record.max_frames() == 1);
	CHECK(record.max_spans() == 1);
	CHECK(record.origin_usec() == 0);
	CaptureRecord early(5, 5, 0);
	early.add_span(span_at(900, 1'200), 1); // begun on a worker before the frame's start
	early.add_frame(frame_of(0.0), marks_at(1'000, 2'000), {});
	CHECK(early.origin_usec() == 900);
}

TEST_CASE("a restart records afresh in the same storage") {
	CaptureRecord record(2, 2, 1);
	record.add_span(span_at(0, 1, 3), 5);
	const std::array<double, 1> counters{ 4.0 };
	record.add_frame(frame_of(1.0), marks_at(0, 10), counters);
	record.add_frame(frame_of(1.0), marks_at(10, 20), counters);
	REQUIRE(record.ended() == CaptureEnd::FRAMES_FULL);
	record.restart();
	CHECK(record.ended() == CaptureEnd::RECORDING);
	CHECK(record.frames().empty());
	CHECK(record.spans().empty());
	CHECK(record.threads() == 0);
	CHECK(record.max_frames() == 2);
	record.add_span(span_at(30, 31, 1), 0);
	CHECK(record.add_frame(frame_of(2.0), marks_at(30, 40), counters));
	CHECK(record.counters_of(0)[0] == 4.0);
	CHECK(record.spans_of(record.frames()[0]).size() == 1);
	CHECK(record.threads() == 1);
}

TEST_CASE("the GPU's passes that do not fit are counted, and never end the record") {
	CaptureRecord record(2, 3, 0);
	record.reserve_gpu();
	const std::array<gubbins::GpuPassSpan, 2> spans{ { { 0, 0, 5 }, { 1, 5, 9 } } };
	CHECK(record.add_gpu_frame(10, spans));
	CHECK_FALSE(record.add_gpu_frame(20, spans));
	CHECK(record.gpu_frames_dropped() == 1);
	REQUIRE(record.gpu_frames().size() == 1);
	CHECK(record.gpu_spans_of(record.gpu_frames()[0]).size() == 2);
	CHECK(record.ended() == CaptureEnd::RECORDING);
	record.end(CaptureEnd::ASKED);
	CHECK_FALSE(record.add_gpu_frame(30, {}));
	CHECK(record.gpu_frames_dropped() == 1);
}
