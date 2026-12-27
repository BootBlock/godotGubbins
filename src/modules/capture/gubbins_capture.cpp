#include "modules/capture/gubbins_capture.h"

#include <algorithm>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_modules.h"
#include "core/project_setting.h"
#include "core/text.h"
#include "modules/capture/capture_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_STOPPED = "stopped";

GubbinsCapture::StopReason reason_of(capture::CaptureEnd ended) {
	switch (ended) {
		case capture::CaptureEnd::ASKED:
			return GubbinsCapture::STOP_ASKED;
		case capture::CaptureEnd::FRAMES_FULL:
			return GubbinsCapture::STOP_FRAMES_FULL;
		case capture::CaptureEnd::SPANS_FULL:
			return GubbinsCapture::STOP_SPANS_FULL;
		case capture::CaptureEnd::RECORDING:
			break;
	}
	return GubbinsCapture::STOP_NONE;
}

} // namespace

void GubbinsCapture::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("start"), &GubbinsCapture::start);
	ClassDB::bind_method(D_METHOD("stop"), &GubbinsCapture::stop);
	ClassDB::bind_method(D_METHOD("is_recording"), &GubbinsCapture::is_recording);
	ClassDB::bind_method(D_METHOD("set_max_frames", "frames"), &GubbinsCapture::set_max_frames);
	ClassDB::bind_method(D_METHOD("get_max_frames"), &GubbinsCapture::get_max_frames);
	ClassDB::bind_method(D_METHOD("set_max_spans", "spans"), &GubbinsCapture::set_max_spans);
	ClassDB::bind_method(D_METHOD("get_max_spans"), &GubbinsCapture::get_max_spans);
	ClassDB::bind_method(D_METHOD("set_gpu_passes", "keep"), &GubbinsCapture::set_gpu_passes);
	ClassDB::bind_method(D_METHOD("get_gpu_passes"), &GubbinsCapture::get_gpu_passes);
	ClassDB::bind_method(D_METHOD("get_gpu_frame_count"), &GubbinsCapture::get_gpu_frame_count);
	ClassDB::bind_method(D_METHOD("get_dropped_gpu_frames"), &GubbinsCapture::get_dropped_gpu_frames);
	ClassDB::bind_method(D_METHOD("get_frame_count"), &GubbinsCapture::get_frame_count);
	ClassDB::bind_method(D_METHOD("get_span_count"), &GubbinsCapture::get_span_count);
	ClassDB::bind_method(D_METHOD("get_stop_reason"), &GubbinsCapture::get_stop_reason);
	ClassDB::bind_method(D_METHOD("get_dropped_spans"), &GubbinsCapture::get_dropped_spans);
	ClassDB::bind_method(D_METHOD("get_scope_names"), &GubbinsCapture::get_scope_names);
	ClassDB::bind_method(D_METHOD("get_scope_calls", "name"), &GubbinsCapture::get_scope_calls);
	ClassDB::bind_method(D_METHOD("get_threads"), &GubbinsCapture::get_threads);
	ClassDB::bind_static_method("GubbinsCapture", D_METHOD("get_counter_ids"), &GubbinsCapture::get_counter_ids);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_frames", godot::PROPERTY_HINT_RANGE, "1,1000000,1,or_greater"),
			"set_max_frames", "get_max_frames");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_spans", godot::PROPERTY_HINT_RANGE, "1,100000000,1,or_greater"),
			"set_max_spans", "get_max_spans");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gpu_passes"), "set_gpu_passes", "get_gpu_passes");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_STOPPED, PropertyInfo(Variant::INT, "reason")));
	BIND_ENUM_CONSTANT(STOP_NONE);
	BIND_ENUM_CONSTANT(STOP_ASKED);
	BIND_ENUM_CONSTANT(STOP_FRAMES_FULL);
	BIND_ENUM_CONSTANT(STOP_SPANS_FULL);
}

GubbinsCapture::GubbinsCapture() :
		max_frames_(read_setting(CAPTURE_MAX_FRAMES_SETTING, DEFAULT_CAPTURE_MAX_FRAMES)),
		max_spans_(read_setting(CAPTURE_MAX_SPANS_SETTING, DEFAULT_CAPTURE_MAX_SPANS)),
		gpu_passes_(read_setting(CAPTURE_GPU_PASSES_SETTING, DEFAULT_CAPTURE_GPU_PASSES)) {}

GubbinsCapture::~GubbinsCapture() {
	release_holds();
}

void GubbinsCapture::set_max_frames(int64_t frames) {
	ERR_FAIL_COND_MSG(is_recording(), "GubbinsCapture: max_frames is set before start, never while it records.");
	max_frames_ = std::max<int64_t>(frames, 1);
}

void GubbinsCapture::set_max_spans(int64_t spans) {
	ERR_FAIL_COND_MSG(is_recording(), "GubbinsCapture: max_spans is set before start, never while it records.");
	max_spans_ = std::max<int64_t>(spans, 1);
}

void GubbinsCapture::set_gpu_passes(bool keep) {
	ERR_FAIL_COND_MSG(is_recording(), "GubbinsCapture: gpu_passes is set before start, never while it records.");
	gpu_passes_ = keep;
}

godot::PackedStringArray GubbinsCapture::get_counter_ids() {
	godot::PackedStringArray ids;
	for (const std::string_view id : CaptureCounters::IDS) {
		ids.push_back(string_of(id));
	}
	return ids;
}

bool GubbinsCapture::is_recording() const {
	return holding_ && record_ != nullptr && record_->ended() == capture::CaptureEnd::RECORDING;
}

bool GubbinsCapture::start() {
	capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	if (!GubbinsModules::is_active(CAPTURE_MODULE) || recorder == nullptr) {
		return false;
	}
	if (is_recording()) {
		return true;
	}
	if (holding_) {
		// It ended itself this frame and has not said so yet: it says so now, before it records afresh.
		release_holds();
		announce_stop();
	}
	record_ = std::make_shared<capture::CaptureRecord>(static_cast<std::size_t>(max_frames_),
			static_cast<std::size_t>(max_spans_), CaptureCounters::IDS.size());
	counters_.hold();

	recorder->acquire();
	recorder->add_sink(&sink_);
	dropped_at_start_ = recorder->dropped_spans();
	dropped_ = 0;
	holding_ = true;
	if (GpuPassTrack *track = gpu_passes_ ? gpu_pass_track() : nullptr; track != nullptr && track->hold(gpu_listener_)) {
		holding_gpu_ = true;
		record_->reserve_gpu();
	}
	return true;
}

void GubbinsCapture::stop() {
	if (!holding_) {
		return;
	}
	record_->end(capture::CaptureEnd::ASKED);
	release_holds();
	announce_stop();
}

void GubbinsCapture::release_holds() {
	if (!holding_) {
		return;
	}
	holding_ = false;
	if (capture::ScopeRecorder *recorder = capture::ScopeRecorder::get()) {
		dropped_ = recorder->dropped_spans() - dropped_at_start_;
		recorder->remove_sink(&sink_);
		recorder->release();
	}
	counters_.release();
	if (holding_gpu_) {
		holding_gpu_ = false;
		if (GpuPassTrack *track = gpu_pass_track()) {
			// Read before the track may forget them with its last listener.
			record_->set_gpu_names(track->names());
			track->release(gpu_listener_);
		}
	}
}

void GubbinsCapture::announce_stop() {
	const StopReason reason = get_stop_reason();
	if (reason == STOP_FRAMES_FULL) {
		WARN_PRINT(godot::vformat("GubbinsCapture: stopped after %d frames, its most (%s).", get_frame_count(),
				godot::String(CAPTURE_MAX_FRAMES_SETTING)));
	} else if (reason == STOP_SPANS_FULL) {
		WARN_PRINT(godot::vformat("GubbinsCapture: stopped after %d frames: the next frame's scope spans would have "
								  "passed its most, %d (%s).",
				get_frame_count(), max_spans_, godot::String(CAPTURE_MAX_SPANS_SETTING)));
	}
	emit_signal(SIGNAL_STOPPED, reason);
}

void GubbinsCapture::ended_itself() {
	if (capture::ScopeRecorder *recorder = capture::ScopeRecorder::get()) {
		recorder->remove_sink(&sink_);
	}
	callable_mp_static(&GubbinsCapture::finish_full).bind(get_instance_id()).call_deferred();
}

void GubbinsCapture::finish_full(uint64_t capture_id) {
	GubbinsCapture *ended = godot::Object::cast_to<GubbinsCapture>(godot::ObjectDB::get_instance(capture_id));
	// Passed over where `stop` or a later `start` has said so already.
	if (ended == nullptr || !ended->holding_ || ended->record_->ended() == capture::CaptureEnd::RECORDING) {
		return;
	}
	ended->release_holds();
	ended->announce_stop();
}

void GubbinsCapture::Sink::scope_span(const capture::ScopeSpan &span, std::uint8_t thread) {
	capture_->record_->add_span(span, thread);
}

void GubbinsCapture::Sink::scope_frame(
		const logic::FrameParts &frame, const logic::FrameMarks &marks, const capture::ScopeTotals & /*totals*/) {
	GubbinsCapture &owner = *capture_;
	if (!owner.record_->add_frame(frame, marks, owner.counters_.read())) {
		owner.ended_itself();
	}
}

void GubbinsCapture::GpuListener::gpu_passes(std::int64_t written_usec, std::span<const GpuPassSpan> spans) {
	capture_->record_->add_gpu_frame(written_usec, spans);
}

int64_t GubbinsCapture::get_gpu_frame_count() const {
	return record_ != nullptr ? static_cast<int64_t>(record_->gpu_frames().size()) : 0;
}

int64_t GubbinsCapture::get_dropped_gpu_frames() const {
	return record_ != nullptr ? static_cast<int64_t>(record_->gpu_frames_dropped()) : 0;
}

int64_t GubbinsCapture::get_frame_count() const {
	return record_ != nullptr ? static_cast<int64_t>(record_->frames().size()) : 0;
}

int64_t GubbinsCapture::get_span_count() const {
	return record_ != nullptr ? static_cast<int64_t>(record_->spans().size()) : 0;
}

GubbinsCapture::StopReason GubbinsCapture::get_stop_reason() const {
	return record_ != nullptr ? reason_of(record_->ended()) : STOP_NONE;
}

int64_t GubbinsCapture::get_dropped_spans() const {
	if (holding_) {
		if (const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get()) {
			return static_cast<int64_t>(recorder->dropped_spans() - dropped_at_start_);
		}
	}
	return static_cast<int64_t>(dropped_);
}

godot::PackedStringArray GubbinsCapture::get_scope_names() const {
	godot::PackedStringArray names;
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	if (record_ == nullptr || recorder == nullptr) {
		return names;
	}
	for (const capture::ScopeId id : record_->scope_ids()) {
		names.push_back(godot::String(recorder->name_of(id)));
	}
	return names;
}

int64_t GubbinsCapture::get_scope_calls(const godot::StringName &name) const {
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	if (record_ == nullptr || recorder == nullptr) {
		return 0;
	}
	const std::optional<capture::ScopeId> id = recorder->find_id(name);
	if (!id.has_value()) {
		return 0;
	}
	const auto spans = record_->spans();
	return static_cast<int64_t>(std::count_if(spans.begin(), spans.end(),
			[&](const capture::CapturedSpan &kept) { return kept.span.id == *id; }));
}

godot::PackedStringArray GubbinsCapture::get_threads() const {
	godot::PackedStringArray threads;
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	if (record_ == nullptr || recorder == nullptr) {
		return threads;
	}
	const std::vector<std::string> names = recorder->thread_names();
	for (std::size_t place = 0; place < names.size(); ++place) {
		if ((record_->threads() & (std::uint64_t{ 1 } << place)) != 0) {
			threads.push_back(string_of(names[place]));
		}
	}
	return threads;
}

} // namespace gubbins
