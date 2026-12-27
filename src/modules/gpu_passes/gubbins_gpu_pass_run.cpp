#include "modules/gpu_passes/gubbins_gpu_pass_run.h"

#include <algorithm>
#include <utility>
#include <vector>

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_modules.h"
#include "modules/gpu_passes/gpu_passes_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_FINISHED = "finished";

/// The runs on the game's device that have not finished, kept so that a script may await one it does not hold.
std::vector<godot::Ref<GubbinsGpuPassRun>> &kept_runs() {
	static std::vector<godot::Ref<GubbinsGpuPassRun>> runs;
	return runs;
}

} // namespace

void GubbinsGpuPassRun::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("begin", "frames", "warm_up"), &GubbinsGpuPassRun::begin, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("add_frame", "number", "names", "gpu_nsec"), &GubbinsGpuPassRun::add_frame);
	ClassDB::bind_method(D_METHOD("stop"), &GubbinsGpuPassRun::stop);
	ClassDB::bind_method(D_METHOD("is_recording"), &GubbinsGpuPassRun::is_recording);
	ClassDB::bind_method(D_METHOD("get_frame_count"), &GubbinsGpuPassRun::get_frame_count);
	ClassDB::bind_method(D_METHOD("get_result"), &GubbinsGpuPassRun::get_result);
	ClassDB::bind_method(D_METHOD("set_conditions", "conditions"), &GubbinsGpuPassRun::set_conditions);
	ClassDB::bind_method(D_METHOD("get_conditions"), &GubbinsGpuPassRun::get_conditions);
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "conditions"), "set_conditions", "get_conditions");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_FINISHED,
			PropertyInfo(Variant::OBJECT, "result", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsGpuPassResult")));
}

GubbinsGpuPassRun::~GubbinsGpuPassRun() {
	gpu_passes::MarkFeed::shared().release(listener_);
}

void GubbinsGpuPassRun::prepare(int64_t frames, int64_t warm_up) {
	measured_ = {};
	measured_.grammar = grammar_in_force();
	measured_.warm_up = std::max<int64_t>(warm_up, 0);
	measured_.run.start(static_cast<std::size_t>(frames), static_cast<std::size_t>(measured_.warm_up));
	reader_ = gpu_passes::MarkReader(measured_.grammar);
	unused_ = {};
	result_.unref();
}

bool GubbinsGpuPassRun::is_length(int64_t frames) {
	ERR_FAIL_COND_V_MSG(frames < 1 || frames > MAX_FRAMES, false,
			godot::vformat("GubbinsGpuPassRun: a run has 1 to %d frames (%d asked).", MAX_FRAMES, frames));
	return true;
}

bool GubbinsGpuPassRun::begin(int64_t frames, int64_t warm_up) {
	if (!is_length(frames)) {
		return false;
	}
	if (state_ != State::IDLE || !GubbinsModules::is_active(GPU_PASSES_MODULE)) {
		return false;
	}
	prepare(frames, warm_up);
	live_ = false;
	state_ = State::RECORDING;
	return true;
}

void GubbinsGpuPassRun::record(int64_t frames, int64_t warm_up) {
	prepare(frames, warm_up);
	live_ = true;
	state_ = State::RECORDING;
	kept_runs().emplace_back(this);
	if (!GubbinsModules::is_active(GPU_PASSES_MODULE)) {
		measured_.reason = GubbinsGpuPassResult::REASON_MODULE_OFF;
	} else if (!gpu_passes::MarkFeed::shared().hold(listener_)) {
		measured_.reason = GubbinsGpuPassResult::REASON_NO_RENDERING_DEVICE;
	}
	if (measured_.reason != GubbinsGpuPassResult::REASON_AVAILABLE) {
		finish_later();
	}
}

bool GubbinsGpuPassRun::add_frame(
		int64_t number, const godot::PackedStringArray &names, const godot::PackedInt64Array &gpu_nsec) {
	ERR_FAIL_COND_V_MSG(names.size() != gpu_nsec.size(), false,
			"GubbinsGpuPassRun: add_frame takes one time for each name.");
	ERR_FAIL_COND_V_MSG(number < 0, false, "GubbinsGpuPassRun: a frame's number is 0 or more.");
	if (state_ != State::RECORDING || live_) {
		return false;
	}
	fed_.number = static_cast<std::uint64_t>(number);
	fed_.names.assign(names.ptr(), names.ptr() + names.size());
	fed_.gpu_nsec.assign(gpu_nsec.ptr(), gpu_nsec.ptr() + gpu_nsec.size());
	return take(fed_);
}

bool GubbinsGpuPassRun::take(const gpu_passes::GpuFrame &frame) {
	if (!frame.measured) {
		return measured_.run.leave_out(frame.number);
	}
	reader_.read(frame);
	const bool taken = measured_.run.add(reader_.table(), frame.number, frame.names.size());
	if (measured_.run.full()) {
		finish_later();
	}
	return taken;
}

void GubbinsGpuPassRun::Listener::gpu_frame(const gpu_passes::GpuFrame &frame) {
	run_->take(frame);
	if (run_->unused_.reached(
				frame.measured, static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()))) {
		run_->give_up(GubbinsGpuPassResult::REASON_HEADSET_UNUSED);
	}
}

void GubbinsGpuPassRun::Listener::gpu_frames_lost() {
	// A game that reads back from the GPU in every frame leaves nothing to measure: the run ends with what it has.
	run_->give_up(GubbinsGpuPassResult::REASON_MARKS_LOST);
}

void GubbinsGpuPassRun::give_up(GubbinsGpuPassResult::Reason reason) {
	if (state_ != State::RECORDING) {
		return;
	}
	measured_.reason = reason;
	measured_.stopped = true;
	finish_later();
}

void GubbinsGpuPassRun::stop() {
	give_up(GubbinsGpuPassResult::REASON_AVAILABLE);
}

void GubbinsGpuPassRun::finish_later() {
	state_ = State::ENDING;
	gpu_passes::MarkFeed::shared().release(listener_);
	callable_mp_static(&GubbinsGpuPassRun::finish_deferred).bind(get_instance_id()).call_deferred();
}

void GubbinsGpuPassRun::finish_deferred(uint64_t run_id) {
	auto *run = godot::Object::cast_to<GubbinsGpuPassRun>(godot::ObjectDB::get_instance(run_id));
	if (run != nullptr && run->state_ == State::ENDING) {
		run->finish();
	}
}

void GubbinsGpuPassRun::finish() {
	// Held past the end of its place among the kept runs, which may be the last hold on it.
	const godot::Ref<GubbinsGpuPassRun> self(this);
	gpu_passes::MarkFeed::shared().release(listener_);
	std::erase(kept_runs(), self);
	state_ = State::IDLE;
	measured_.table = reader_.table();
	measured_.conditions = conditions_.duplicate(true);
	result_ = GubbinsGpuPassResult::make(std::exchange(measured_, {}));
	reader_ = gpu_passes::MarkReader();
	emit_signal(SIGNAL_FINISHED, result_);
}

void GubbinsGpuPassRun::drop_all() {
	kept_runs().clear();
}

} // namespace gubbins
