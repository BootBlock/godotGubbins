#include "modules/capture/logic/capture_json.h"

#include <cmath>
#include <vector>

#include "modules/capture/logic/export_text.h"
#include "modules/capture/logic/scope_totals.h"

namespace gubbins::capture {

namespace {

constexpr int MS_PLACES = 3;
constexpr int SECONDS_PLACES = 6;

void append_member(std::string &out, std::string_view key) {
	append_json_string(out, key);
	out += ':';
}

void append_ms_member(std::string &out, std::string_view key, double ms) {
	out += ',';
	append_member(out, key);
	append_fixed(out, ms, MS_PLACES);
}

std::string_view scope_name(const CaptureNames &names, ScopeId id) {
	return id < names.scopes.size() ? std::string_view(names.scopes[id]) : std::string_view();
}

} // namespace

std::string capture_json(const CaptureRecord &record, const CaptureNames &names, std::string_view summary_json) {
	std::string json = "{";
	append_member(json, "summary");
	json += summary_json.empty() ? std::string_view("{}") : summary_json;
	json += ',';
	append_member(json, "counters");
	json += '[';
	for (std::size_t index = 0; index < names.counters.size(); ++index) {
		if (index > 0) {
			json += ',';
		}
		append_json_string(json, names.counters[index]);
	}
	json += "],";
	append_member(json, "scopes");
	json += '[';
	const std::vector<ScopeId> scopes = record.scope_ids();
	for (std::size_t index = 0; index < scopes.size(); ++index) {
		if (index > 0) {
			json += ',';
		}
		append_json_string(json, scope_name(names, scopes[index]));
	}
	json += "],";
	append_member(json, "frames");
	json += "[\n";

	const std::int64_t origin = record.origin_usec();
	ScopeTotals totals;
	const auto frames = record.frames();
	for (std::size_t index = 0; index < frames.size(); ++index) {
		const CapturedFrame &frame = frames[index];
		json += index > 0 ? ",\n{" : "{";
		append_member(json, "frame");
		append_integer(json, static_cast<std::int64_t>(index));
		json += ',';
		append_member(json, "time_s");
		append_fixed(json, static_cast<double>(frame.marks.start_usec - origin) / 1'000'000.0, SECONDS_PLACES);
		append_ms_member(json, "frame_ms", frame.parts.frame_ms);
		append_ms_member(json, "work_ms", frame.parts.work_ms);
		append_ms_member(json, "physics_ms", frame.parts.physics_ms);
		append_ms_member(json, "process_ms", frame.parts.process_ms);
		append_ms_member(json, "draw_ms", frame.parts.draw_ms);
		json += ',';
		append_member(json, "counters");
		json += '{';
		const auto counters = record.counters_of(index);
		for (std::size_t counter = 0; counter < counters.size() && counter < names.counters.size(); ++counter) {
			if (counter > 0) {
				json += ',';
			}
			append_member(json, names.counters[counter]);
			if (std::isfinite(counters[counter])) {
				append_shortest(json, counters[counter]);
			} else {
				json += "null";
			}
		}
		json += "},";
		append_member(json, "scopes");
		json += '{';
		totals.clear();
		for (const CapturedSpan &kept : record.spans_of(frame)) {
			totals.add(kept.span);
		}
		bool first = true;
		for (const ScopeId id : totals.touched()) {
			if (!first) {
				json += ',';
			}
			first = false;
			append_member(json, scope_name(names, id));
			json += '{';
			append_member(json, "ms");
			append_fixed(json, totals.ms(id), MS_PLACES);
			json += ',';
			append_member(json, "calls");
			append_integer(json, static_cast<std::int64_t>(totals.calls(id)));
			json += '}';
		}
		json += "}}";
	}
	json += "\n]}\n";
	return json;
}

} // namespace gubbins::capture
