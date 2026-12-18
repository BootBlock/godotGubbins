#include "modules/capture/logic/capture_csv.h"

#include <cmath>
#include <initializer_list>
#include <vector>

#include "modules/capture/logic/export_text.h"
#include "modules/capture/logic/scope_totals.h"

namespace gubbins::capture {

namespace {

constexpr int MS_PLACES = 3;
constexpr int SECONDS_PLACES = 6;

void append_ms(std::string &out, double ms) {
	out += ',';
	append_fixed(out, ms, MS_PLACES);
}

} // namespace

std::string capture_csv(const CaptureRecord &record, const CaptureNames &names) {
	const std::vector<ScopeId> scopes = record.scope_ids();
	std::string csv;
	for (const std::string_view heading :
			{ CSV_FRAME, CSV_TIME, CSV_FRAME_MS, CSV_WORK_MS, CSV_PHYSICS_MS, CSV_PROCESS_MS, CSV_DRAW_MS }) {
		if (!csv.empty()) {
			csv += ',';
		}
		csv += heading;
	}
	for (const std::string &counter : names.counters) {
		csv += ',';
		append_csv_field(csv, counter);
	}
	for (const ScopeId id : scopes) {
		const std::string name = std::string(CSV_SCOPE_PREFIX) + (id < names.scopes.size() ? names.scopes[id] : "");
		csv += ',';
		append_csv_field(csv, name);
		csv += ',';
		append_csv_field(csv, name + std::string(CSV_CALLS_SUFFIX));
	}
	csv += '\n';

	const std::int64_t origin = record.origin_usec();
	ScopeTotals totals;
	const auto frames = record.frames();
	for (std::size_t index = 0; index < frames.size(); ++index) {
		const CapturedFrame &frame = frames[index];
		append_integer(csv, static_cast<std::int64_t>(index));
		csv += ',';
		append_fixed(csv, static_cast<double>(frame.marks.start_usec - origin) / 1'000'000.0, SECONDS_PLACES);
		append_ms(csv, frame.parts.frame_ms);
		append_ms(csv, frame.parts.work_ms);
		append_ms(csv, frame.parts.physics_ms);
		append_ms(csv, frame.parts.process_ms);
		append_ms(csv, frame.parts.draw_ms);
		for (const double value : record.counters_of(index)) {
			csv += ',';
			if (std::isfinite(value)) {
				append_shortest(csv, value);
			}
		}
		totals.clear();
		for (const CapturedSpan &kept : record.spans_of(frame)) {
			totals.add(kept.span);
		}
		for (const ScopeId id : scopes) {
			append_ms(csv, totals.ms(id));
			csv += ',';
			append_integer(csv, static_cast<std::int64_t>(totals.calls(id)));
		}
		csv += '\n';
	}
	return csv;
}

} // namespace gubbins::capture
