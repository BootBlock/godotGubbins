#include "modules/capture/gubbins_hitch.h"

#include <godot_cpp/core/class_db.hpp>

#include "core/text.h"
#include "modules/capture/capture_counters.h"
#include "modules/capture/scope_recorder.h"

namespace gubbins {

namespace {

constexpr double USEC_PER_SECOND = 1'000'000.0;

} // namespace

void GubbinsHitch::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("get_frame"), &GubbinsHitch::get_frame);
	ClassDB::bind_method(D_METHOD("get_first_frame"), &GubbinsHitch::get_first_frame);
	ClassDB::bind_method(D_METHOD("get_time_s"), &GubbinsHitch::get_time_s);
	ClassDB::bind_method(D_METHOD("get_frame_ms"), &GubbinsHitch::get_frame_ms);
	ClassDB::bind_method(D_METHOD("get_work_ms"), &GubbinsHitch::get_work_ms);
	ClassDB::bind_method(D_METHOD("get_median_frame_ms"), &GubbinsHitch::get_median_frame_ms);
	ClassDB::bind_method(D_METHOD("get_median_work_ms"), &GubbinsHitch::get_median_work_ms);
	ClassDB::bind_method(D_METHOD("get_largest_part"), &GubbinsHitch::get_largest_part);
	ClassDB::bind_method(D_METHOD("get_top_scopes"), &GubbinsHitch::get_top_scopes);
	ClassDB::bind_method(D_METHOD("get_counter_changes"), &GubbinsHitch::get_counter_changes);
	ClassDB::bind_method(D_METHOD("get_scene_path"), &GubbinsHitch::get_scene_path);
	ClassDB::bind_method(D_METHOD("get_pre_roll_frames"), &GubbinsHitch::get_pre_roll_frames);
	ClassDB::bind_method(D_METHOD("get_run_frames"), &GubbinsHitch::get_run_frames);
	ClassDB::bind_method(D_METHOD("get_post_roll_frames"), &GubbinsHitch::get_post_roll_frames);
	ClassDB::bind_method(D_METHOD("get_frame_count"), &GubbinsHitch::get_frame_count);
	ClassDB::bind_method(D_METHOD("get_dropped_spans"), &GubbinsHitch::get_dropped_spans);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &GubbinsHitch::to_dictionary);
}

GubbinsHitch::GubbinsHitch(const capture::Hitch &hitch, const godot::String &scene_path) :
		hitch_(hitch), scene_path_(scene_path) {}

const capture::CapturedFrame *GubbinsHitch::peak() const {
	if (hitch_.record == nullptr || hitch_.summary.peak >= hitch_.record->frames().size()) {
		return nullptr;
	}
	return &hitch_.record->frames()[hitch_.summary.peak];
}

double GubbinsHitch::get_time_s() const {
	const capture::CapturedFrame *frame = peak();
	return frame != nullptr ? static_cast<double>(frame->marks.start_usec) / USEC_PER_SECOND : 0.0;
}

double GubbinsHitch::get_frame_ms() const {
	const capture::CapturedFrame *frame = peak();
	return frame != nullptr ? frame->parts.frame_ms : 0.0;
}

double GubbinsHitch::get_work_ms() const {
	const capture::CapturedFrame *frame = peak();
	return frame != nullptr ? frame->parts.work_ms : 0.0;
}

godot::String GubbinsHitch::get_largest_part() const {
	const capture::CapturedFrame *frame = peak();
	return frame != nullptr ? godot::String(capture::hitch_part_name(capture::largest_part(frame->parts))) :
							  godot::String();
}

int64_t GubbinsHitch::get_frame_count() const {
	return hitch_.record != nullptr ? static_cast<int64_t>(hitch_.record->frames().size()) : 0;
}

godot::Array GubbinsHitch::top_scopes(const std::vector<std::string> &scope_names) const {
	godot::Array scopes;
	for (std::size_t index = 0; index < hitch_.summary.top_scope_count; ++index) {
		const capture::HitchScope &scope = hitch_.summary.top_scopes[index];
		godot::Dictionary described;
		described["name"] = scope.id < scope_names.size() ? string_of(scope_names[scope.id]) : godot::String();
		described["ms"] = scope.ms;
		described["calls"] = static_cast<int64_t>(scope.calls);
		scopes.push_back(described);
	}
	return scopes;
}

godot::Array GubbinsHitch::get_top_scopes() const {
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	return recorder != nullptr ? top_scopes(recorder->names_utf8()) : godot::Array();
}

godot::Array GubbinsHitch::get_counter_changes() const {
	godot::Array changes;
	if (hitch_.record == nullptr) {
		return changes;
	}
	for (const capture::CounterChange &change : capture::counter_changes(hitch_, CaptureCounters::compiles())) {
		godot::Dictionary described;
		described["id"] = change.counter < CaptureCounters::IDS.size() ?
				string_of(CaptureCounters::IDS[change.counter]) :
				godot::String();
		described["before"] = change.before;
		described["after"] = change.after;
		changes.push_back(described);
	}
	return changes;
}

godot::Dictionary GubbinsHitch::describe(const std::vector<std::string> &scope_names) const {
	godot::Dictionary described;
	described["frame"] = get_frame();
	described["first_frame"] = get_first_frame();
	described["time_s"] = get_time_s();
	described["frame_ms"] = get_frame_ms();
	described["work_ms"] = get_work_ms();
	described["median_frame_ms"] = get_median_frame_ms();
	described["median_work_ms"] = get_median_work_ms();
	described["largest_part"] = get_largest_part();
	described["top_scopes"] = top_scopes(scope_names);
	described["counter_changes"] = get_counter_changes();
	described["scene_path"] = scene_path_;
	described["pre_roll_frames"] = get_pre_roll_frames();
	described["run_frames"] = get_run_frames();
	described["post_roll_frames"] = get_post_roll_frames();
	described["frame_count"] = get_frame_count();
	described["dropped_spans"] = get_dropped_spans();
	return described;
}

godot::Dictionary GubbinsHitch::to_dictionary() const {
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	return describe(recorder != nullptr ? recorder->names_utf8() : std::vector<std::string>());
}

} // namespace gubbins
