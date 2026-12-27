#include "modules/capture/logic/capture_trace.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "modules/capture/logic/export_text.h"
#include "modules/capture/logic/gpu_track.h"

namespace gubbins::capture {

namespace {

constexpr std::string_view PROCESS_NAME = "godotGubbins capture";
constexpr std::string_view FRAMES_THREAD_NAME = "Frames";

/// What an event of the trace is, in the order events at one `ts` and of one length are written.
enum class Kind : std::uint8_t {
	FRAME,
	PROCESS,
	DRAW,
	PHYSICS,
	SCOPE,
	GPU,
	COUNTER,
};

struct Event {
	std::int64_t ts = 0;
	std::int64_t dur = 0;
	Kind kind = Kind::FRAME;
	/// The frame's index (a frame's part, a counter) or the span's (a scope, a GPU pass).
	std::uint32_t index = 0;
	/// A counter's place among the counters.
	std::uint32_t counter = 0;
};

bool before(const Event &a, const Event &b) {
	if (a.ts != b.ts) {
		return a.ts < b.ts;
	}
	const bool a_counter = a.kind == Kind::COUNTER;
	const bool b_counter = b.kind == Kind::COUNTER;
	if (a_counter != b_counter) {
		return b_counter;
	}
	if (a.dur != b.dur) {
		return a.dur > b.dur;
	}
	return a.kind < b.kind;
}

void open_event(std::string &out, std::string_view name, std::string_view category, char phase, std::int64_t ts,
		std::int64_t tid) {
	out += ",\n{\"name\":";
	append_json_string(out, name);
	if (!category.empty()) {
		out += ",\"cat\":\"";
		out += category;
		out += '"';
	}
	out += ",\"ph\":\"";
	out += phase;
	out += "\",\"ts\":";
	append_integer(out, ts);
	out += ",\"pid\":";
	append_integer(out, TRACE_PROCESS);
	out += ",\"tid\":";
	append_integer(out, tid);
}

void metadata(std::string &out, std::string_view kind, std::int64_t tid, std::string_view key, std::string_view name,
		std::int64_t number) {
	open_event(out, kind, {}, 'M', 0, tid);
	out += ",\"args\":{\"";
	out += key;
	out += "\":";
	if (key == "name") {
		append_json_string(out, name);
	} else {
		append_integer(out, number);
	}
	out += "}}";
}

std::int64_t usec_of(double ms) {
	return static_cast<std::int64_t>(std::llround(ms * 1000.0));
}

} // namespace

std::string capture_trace(const CaptureRecord &record, const CaptureNames &names, std::string_view summary_json) {
	const auto frames = record.frames();
	const auto spans = record.spans();
	const std::int64_t origin = record.origin_usec();

	std::vector<Event> events;
	const std::vector<GpuEvent> passes = gpu_events(record);
	events.reserve(frames.size() * (4 + record.counter_count()) + spans.size() + passes.size());
	for (std::size_t index = 0; index < frames.size(); ++index) {
		const CapturedFrame &frame = frames[index];
		const logic::FrameMarks &marks = frame.marks;
		const auto frame_index = static_cast<std::uint32_t>(index);
		const std::int64_t start = marks.start_usec - origin;
		events.push_back(Event{ start, marks.end_usec - marks.start_usec, Kind::FRAME, frame_index, 0 });
		if (frame.parts.process_ms > 0.0) {
			events.push_back(Event{ start, usec_of(frame.parts.process_ms), Kind::PROCESS, frame_index, 0 });
		}
		if (marks.draw_start_usec >= 0) {
			events.push_back(Event{ marks.draw_start_usec - origin, marks.draw_end_usec - marks.draw_start_usec,
					Kind::DRAW, frame_index, 0 });
		}
		if (marks.physics_start_usec >= 0) {
			events.push_back(Event{ marks.physics_start_usec - origin, marks.end_usec - marks.physics_start_usec,
					Kind::PHYSICS, frame_index, 0 });
		}
		const auto counters = record.counters_of(index);
		for (std::size_t counter = 0; counter < counters.size(); ++counter) {
			if (std::isfinite(counters[counter])) {
				events.push_back(Event{ start, 0, Kind::COUNTER, frame_index, static_cast<std::uint32_t>(counter) });
			}
		}
	}
	for (std::size_t index = 0; index < spans.size(); ++index) {
		const ScopeSpan &span = spans[index].span;
		events.push_back(Event{ span.start_usec - origin, span.end_usec - span.start_usec, Kind::SCOPE,
				static_cast<std::uint32_t>(index), 0 });
	}
	std::uint32_t gpu_lanes = 0;
	for (std::size_t index = 0; index < passes.size(); ++index) {
		const GpuEvent &pass = passes[index];
		events.push_back(Event{ pass.start_usec - origin, pass.end_usec - pass.start_usec, Kind::GPU,
				static_cast<std::uint32_t>(index), 0 });
		gpu_lanes = std::max(gpu_lanes, pass.lane + 1);
	}
	std::stable_sort(events.begin(), events.end(), before);

	std::string trace = "{\"displayTimeUnit\":\"ms\",\"otherData\":";
	trace += summary_json.empty() ? std::string_view("{}") : summary_json;
	trace += ",\"traceEvents\":[\n";
	// The process's name opens the list; every later event is written with a comma before it.
	trace += "{\"name\":\"process_name\",\"ph\":\"M\",\"ts\":0,\"pid\":";
	append_integer(trace, TRACE_PROCESS);
	trace += ",\"tid\":0,\"args\":{\"name\":";
	append_json_string(trace, PROCESS_NAME);
	trace += "}}";
	metadata(trace, "thread_name", TRACE_FRAMES_THREAD, "name", FRAMES_THREAD_NAME, 0);
	metadata(trace, "thread_sort_index", TRACE_FRAMES_THREAD, "sort_index", {}, 0);
	for (std::size_t thread = 0; thread < 64; ++thread) {
		if ((record.threads() & (std::uint64_t{ 1 } << thread)) == 0) {
			continue;
		}
		const std::int64_t tid = TRACE_FIRST_THREAD + static_cast<std::int64_t>(thread);
		const std::string name =
				thread < names.threads.size() ? names.threads[thread] : "Thread " + std::to_string(thread);
		metadata(trace, "thread_name", tid, "name", name, 0);
		metadata(trace, "thread_sort_index", tid, "sort_index", {}, tid);
	}
	for (std::uint32_t lane = 0; lane < gpu_lanes; ++lane) {
		const std::int64_t tid = TRACE_GPU_THREAD + lane;
		metadata(trace, "thread_name", tid, "name", lane == 0 ? "GPU" : "GPU " + std::to_string(lane + 1), 0);
		metadata(trace, "thread_sort_index", tid, "sort_index", {}, tid);
	}

	for (const Event &event : events) {
		switch (event.kind) {
			case Kind::FRAME:
			case Kind::PROCESS:
			case Kind::DRAW:
			case Kind::PHYSICS: {
				constexpr std::string_view PART_NAMES[] = { "Frame", "Process", "Draw", "Physics" };
				open_event(trace, PART_NAMES[static_cast<std::size_t>(event.kind)], "frame", 'X', event.ts,
						TRACE_FRAMES_THREAD);
				trace += ",\"dur\":";
				append_integer(trace, event.dur);
				trace += ",\"args\":{\"frame\":";
				append_integer(trace, event.index);
				trace += "}}";
				break;
			}
			case Kind::SCOPE: {
				const CapturedSpan &kept = spans[event.index];
				const std::string_view name =
						kept.span.id < names.scopes.size() ? std::string_view(names.scopes[kept.span.id]) : "";
				open_event(trace, name, "scope", 'X', event.ts, TRACE_FIRST_THREAD + kept.thread);
				trace += ",\"dur\":";
				append_integer(trace, event.dur);
				trace += ",\"args\":{\"depth\":";
				append_integer(trace, kept.span.depth);
				trace += "}}";
				break;
			}
			case Kind::GPU: {
				const GpuEvent &pass = passes[event.index];
				const std::string_view name =
						pass.name < names.gpu_passes.size() ? std::string_view(names.gpu_passes[pass.name]) : "";
				open_event(trace, name, "gpu", 'X', event.ts, TRACE_GPU_THREAD + pass.lane);
				trace += ",\"dur\":";
				append_integer(trace, event.dur);
				trace += ",\"args\":{\"ms\":";
				append_fixed(trace, static_cast<double>(pass.nsec) / 1'000'000.0, 6);
				trace += "}}";
				break;
			}
			case Kind::COUNTER: {
				const std::string_view name = event.counter < names.counters.size() ?
						std::string_view(names.counters[event.counter]) :
						std::string_view("counter");
				open_event(trace, name, "counter", 'C', event.ts, TRACE_FRAMES_THREAD);
				trace += ",\"args\":{\"value\":";
				append_shortest(trace, record.counters_of(event.index)[event.counter]);
				trace += "}}";
				break;
			}
		}
	}
	trace += "\n]}\n";
	return trace;
}

} // namespace gubbins::capture
