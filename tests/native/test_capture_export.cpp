// Pins the capture's export as text: the CSV's columns and values, and the Chrome trace's events, their order and
// fields. The regressions each catches: a column renamed, moved or missing (PresentMon's names where the meaning
// matches), a frame's part written under another's heading, a scope's time a frame counted twice or from another
// frame, a heading with a comma not quoted, an unread counter written as a number; in the trace, an event before the
// metadata or out of `ts` order, an enclosing event written after what it encloses, a part placed at the wrong time or
// on a scope's thread, a scope on the wrong thread, a field the Trace Event Format requires missing, a name not
// escaped, and an unread counter written; in the JSON, a frame's scope totals or an unread counter written wrongly.
#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "modules/capture/logic/capture_csv.h"
#include "modules/capture/logic/capture_json.h"
#include "modules/capture/logic/capture_trace.h"

using gubbins::capture::capture_csv;
using gubbins::capture::capture_json;
using gubbins::capture::capture_trace;
using gubbins::capture::CaptureNames;
using gubbins::capture::CaptureRecord;
using gubbins::capture::ScopeSpan;
using gubbins::logic::FrameMarks;
using gubbins::logic::FrameParts;

namespace {

constexpr double UNREAD = std::numeric_limits<double>::quiet_NaN();

ScopeSpan span_of(gubbins::capture::ScopeId id, std::int64_t start, std::int64_t end, std::uint8_t depth = 0) {
	ScopeSpan span;
	span.id = id;
	span.start_usec = start;
	span.end_usec = end;
	span.depth = depth;
	return span;
}

/// Two frames from 1 s of uptime: the first with a physics step, a process step and a draw, and scopes on the main
/// thread (place 0) and a worker (place 2); the second with no physics and an unread counter.
CaptureRecord sample_record() {
	CaptureRecord record(10, 10, 2);
	record.add_span(span_of(0, 1'000'500, 1'001'500), 0); // "ai.think", 1 ms
	record.add_span(span_of(0, 1'002'000, 1'002'500), 0); // again, 0.5 ms
	record.add_span(span_of(1, 1'001'000, 1'004'000), 2); // "load, chunk" on a worker
	FrameMarks first;
	first.start_usec = 1'000'000;
	first.end_usec = 1'016'000;
	first.draw_start_usec = 1'004'000;
	first.draw_end_usec = 1'006'000;
	first.physics_start_usec = 1'010'000;
	const std::array<double, 2> counters{ 120.0, 1'048'576.0 };
	REQUIRE(record.add_frame(FrameParts{ 16.0, 6.0, 4.0, 2.0, 12.0 }, first, counters));

	FrameMarks second;
	second.start_usec = 1'016'000;
	second.end_usec = 1'033'000;
	second.draw_start_usec = 1'020'000;
	second.draw_end_usec = 1'021'000;
	const std::array<double, 2> unread{ 130.0, UNREAD };
	REQUIRE(record.add_frame(FrameParts{ 17.0, 0.0, 4.0, 1.0, 5.0 }, second, unread));
	return record;
}

CaptureNames sample_names() {
	CaptureNames names;
	names.scopes = { "ai.think", "load, chunk" };
	names.threads = { "Main thread", "Thread 1", "Thread 2" };
	names.counters = { "draw_calls", "static_memory" };
	return names;
}

std::vector<std::string> lines_of(const std::string &text) {
	std::vector<std::string> lines;
	std::istringstream stream(text);
	for (std::string line; std::getline(stream, line);) {
		lines.push_back(line);
	}
	return lines;
}

/// The trace's event lines (one event a line, after the opening line).
std::vector<std::string> events_of(const std::string &trace) {
	std::vector<std::string> events;
	for (const std::string &line : lines_of(trace)) {
		if (line.find("\"ph\":") != std::string::npos) {
			events.push_back(line);
		}
	}
	return events;
}

/// The integer after `"<key>":` in `event`, or -1.
long long field(const std::string &event, const std::string &key) {
	const std::size_t at = event.find("\"" + key + "\":");
	return at == std::string::npos ? -1 : std::stoll(event.substr(at + key.size() + 3));
}

bool has(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("the CSV's columns: PresentMon's names where they match, then the parts, counters and scopes") {
	const std::vector<std::string> lines = lines_of(capture_csv(sample_record(), sample_names()));
	REQUIRE(lines.size() == 3);
	CHECK(lines[0] ==
			"Frame,TimeInSeconds,MsBetweenPresents,MsCPUBusy,MsPhysics,MsProcess,MsDraw,draw_calls,static_memory,"
			"Scope:ai.think,Scope:ai.think:Calls,\"Scope:load, chunk\",\"Scope:load, chunk:Calls\"");
	CHECK(lines[1] == "0,0.000000,16.000,12.000,6.000,4.000,2.000,120,1048576,1.500,2,3.000,1");
	// The second frame: no scope, and an unread counter left empty.
	CHECK(lines[2] == "1,0.016000,17.000,5.000,0.000,4.000,1.000,130,,0.000,0,0.000,0");
}

TEST_CASE("the trace opens with its metadata, then every event in ts order, enclosing events first") {
	const std::string trace = capture_trace(sample_record(), sample_names(), "{\"suite_version\":\"0.1.0\"}");
	CHECK(trace.starts_with("{\"displayTimeUnit\":\"ms\",\"otherData\":{\"suite_version\":\"0.1.0\"},\"traceEvents\":["));
	const std::vector<std::string> events = events_of(trace);
	std::size_t metadata = 0;
	while (metadata < events.size() && has(events[metadata], "\"ph\":\"M\"")) {
		++metadata;
	}
	// The process, the Frames thread, and each thread a span ran on (main, place 2): a name and a sort order each.
	CHECK(metadata == 7);
	CHECK(has(events[0], "\"name\":\"process_name\""));
	CHECK(has(trace, "\"tid\":2,\"args\":{\"name\":\"Main thread\"}"));
	CHECK(has(trace, "\"tid\":4,\"args\":{\"name\":\"Thread 2\"}"));
	CHECK_FALSE(has(trace, "\"name\":\"Thread 1\"")); // no span ran on it

	long long last_ts = -1;
	long long last_dur = 0;
	for (std::size_t index = metadata; index < events.size(); ++index) {
		const std::string &event = events[index];
		INFO(event);
		CHECK_FALSE(has(event, "\"ph\":\"M\""));
		CHECK(field(event, "pid") == 1);
		CHECK(field(event, "tid") >= 1);
		const long long ts = field(event, "ts");
		CHECK(ts >= last_ts);
		const bool complete = has(event, "\"ph\":\"X\"");
		const long long dur = complete ? field(event, "dur") : 0;
		if (complete) {
			CHECK(dur >= 0);
			if (ts == last_ts) {
				CHECK(dur <= last_dur); // at one ts, the longer first
			}
		} else {
			CHECK(has(event, "\"ph\":\"C\""));
		}
		last_ts = ts;
		last_dur = dur;
	}
}

TEST_CASE("the trace places each frame's parts, counters and scopes at their times and on their threads") {
	const std::string trace = capture_trace(sample_record(), sample_names(), {});
	const std::vector<std::string> events = events_of(trace);
	const auto find = [&](const std::string &part) {
		for (const std::string &event : events) {
			if (has(event, part)) {
				return event;
			}
		}
		return std::string();
	};
	const std::string frame = find("\"name\":\"Frame\"");
	CHECK(field(frame, "ts") == 0);
	CHECK(field(frame, "dur") == 16'000);
	CHECK(field(frame, "tid") == 1);
	const std::string process = find("\"name\":\"Process\"");
	CHECK(field(process, "ts") == 0);
	CHECK(field(process, "dur") == 4'000);
	const std::string draw = find("\"name\":\"Draw\"");
	CHECK(field(draw, "ts") == 4'000);
	CHECK(field(draw, "dur") == 2'000);
	const std::string physics = find("\"name\":\"Physics\"");
	CHECK(field(physics, "ts") == 10'000);
	CHECK(field(physics, "dur") == 6'000); // to the frame's end
	CHECK(field(physics, "ts") + field(physics, "dur") == field(frame, "ts") + field(frame, "dur"));
	// One Physics event in all: the second frame had none.
	std::size_t physics_events = 0;
	for (const std::string &event : events) {
		physics_events += has(event, "\"name\":\"Physics\"") ? 1 : 0;
	}
	CHECK(physics_events == 1);

	const std::string worker = find("\"name\":\"load, chunk\"");
	CHECK(field(worker, "ts") == 1'000);
	CHECK(field(worker, "dur") == 3'000);
	CHECK(field(worker, "tid") == 4); // place 2, after the Frames thread and the main thread
	CHECK(has(worker, "\"cat\":\"scope\""));
	const std::string think = find("\"name\":\"ai.think\"");
	CHECK(field(think, "tid") == 2);

	const std::string memory = find("\"name\":\"static_memory\"");
	CHECK(has(memory, "\"ph\":\"C\""));
	CHECK(has(memory, "\"args\":{\"value\":1048576}"));
	std::size_t memory_events = 0;
	for (const std::string &event : events) {
		memory_events += has(event, "\"name\":\"static_memory\"") ? 1 : 0;
	}
	CHECK(memory_events == 1); // the unread value is left out
}

TEST_CASE("a name with a quote or a control character is escaped in the trace") {
	CaptureRecord record(2, 2, 0);
	record.add_span(span_of(0, 0, 10), 0);
	FrameMarks marks;
	marks.start_usec = 0;
	marks.end_usec = 100;
	FrameParts parts;
	parts.frame_ms = 0.1;
	record.add_frame(parts, marks, {});
	CaptureNames names;
	names.scopes = { "say \"hi\"\n\\" };
	const std::string trace = capture_trace(record, names, {});
	CHECK(has(trace, "\"name\":\"say \\\"hi\\\"\\n\\\\\""));
}

TEST_CASE("the JSON holds the summary and each frame with its counters and scopes") {
	const std::string json = capture_json(sample_record(), sample_names(), "{\"capture\":{}}");
	CHECK(json.starts_with("{\"summary\":{\"capture\":{}},\"counters\":[\"draw_calls\",\"static_memory\"],"
						   "\"scopes\":[\"ai.think\",\"load, chunk\"],\"frames\":["));
	CHECK(has(json, "{\"frame\":0,\"time_s\":0.000000,\"frame_ms\":16.000,\"work_ms\":12.000,\"physics_ms\":6.000,"
					"\"process_ms\":4.000,\"draw_ms\":2.000,\"counters\":{\"draw_calls\":120,\"static_memory\":1048576},"
					"\"scopes\":{\"ai.think\":{\"ms\":1.500,\"calls\":2},\"load, chunk\":{\"ms\":3.000,\"calls\":1}}}"));
	CHECK(has(json, "\"counters\":{\"draw_calls\":130,\"static_memory\":null},\"scopes\":{}}"));
}

TEST_CASE("the trace draws the GPU's passes on lines of their own") {
	CaptureRecord record = sample_record();
	record.reserve_gpu();
	using gubbins::GpuPassSpan;
	// Written before the capture's first frame: not the capture's.
	const std::array<GpuPassSpan, 1> before{ { { 0, 0, 1'000'000 } } };
	REQUIRE(record.add_gpu_frame(999'000, before));
	// A pass with one inside it, and one that ends after the first does.
	const std::array<GpuPassSpan, 3> first{ { { 1, 2'000'000, 5'000'000 }, { 0, 0, 20'000'000 }, { 2, 4'000'000, 21'000'000 } } };
	REQUIRE(record.add_gpu_frame(1'004'000, first));
	// Written while the GPU still ran the first: it starts where that ends.
	const std::array<GpuPassSpan, 1> second{ { { 0, 0, 1'500 } } };
	REQUIRE(record.add_gpu_frame(1'020'000, second));
	CaptureNames names = sample_names();
	names.gpu_passes = { "Opaque", "water/blur", "async" };
	const std::string trace = capture_trace(record, names, {});

	std::vector<std::string> passes;
	for (const std::string &event : events_of(trace)) {
		if (has(event, "\"cat\":\"gpu\"")) {
			passes.push_back(event);
		}
	}
	REQUIRE(passes.size() == 4);
	CHECK(has(passes[0], "\"name\":\"Opaque\""));
	CHECK(field(passes[0], "ts") == 4'000);
	CHECK(field(passes[0], "dur") == 20'000);
	CHECK(field(passes[0], "tid") == 1000);
	CHECK(has(passes[0], "\"args\":{\"ms\":20.000000}"));
	CHECK(has(passes[1], "\"name\":\"water/blur\""));
	CHECK(field(passes[1], "ts") == 6'000);
	CHECK(field(passes[1], "tid") == 1000);
	CHECK(has(passes[2], "\"name\":\"async\""));
	CHECK(field(passes[2], "tid") == 1001);
	CHECK(field(passes[3], "ts") == 25'000);
	CHECK(field(passes[3], "dur") == 2);
	CHECK(has(passes[3], "\"args\":{\"ms\":0.001500}"));
	CHECK(has(trace, "\"args\":{\"name\":\"GPU\"}"));
	CHECK(has(trace, "\"args\":{\"name\":\"GPU 2\"}"));
	CHECK_FALSE(has(capture_trace(sample_record(), sample_names(), {}), "\"GPU\""));
}
