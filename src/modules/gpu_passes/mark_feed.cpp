#include "modules/gpu_passes/mark_feed.h"

#include <algorithm>

#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/logic/headset_state.h"
#include "core/text.h"

namespace gubbins::gpu_passes {

namespace {

const char *const SIGNAL_PRE_DRAW = "frame_pre_draw";
/// The engine's profiler of its own passes, which turns their marks on.
const char *const VISUAL_PROFILER = "visual";
/// The feed's second mark, in a frame drawn while a headset is not in use.
const char *const UNUSED_MARK = "gubbins headset unused";

/// The feed's own mark for its start number `start`.
godot::String own_mark_of(std::uint64_t start) {
	return "gubbins frame " + godot::String::num_int64(static_cast<int64_t>(start));
}

} // namespace

void MarkReader::read(const GpuFrame &frame) {
	const std::size_t count = frame.names.size();
	if (names_.size() < count) {
		names_.resize(count);
	}
	// Past the last frame's marks the names are older, and still each its own mark's.
	const std::size_t known = marks_.size();
	if (known < count) {
		marks_.resize(count);
	}
	for (std::size_t index = 0; index < count; ++index) {
		if (index >= known || names_[index] != frame.names[index]) {
			names_[index] = frame.names[index];
			marks_[index].name = table_.intern(utf8_of(frame.names[index]));
		}
		marks_[index].gpu_nsec = frame.gpu_nsec[index];
	}
	table_.read({ marks_.data(), count });
}

MarkFeed &MarkFeed::shared() {
	static MarkFeed feed;
	return feed;
}

bool MarkFeed::has_device() {
	return godot::RenderingServer::get_singleton()->get_rendering_device() != nullptr;
}

bool MarkFeed::hold(GpuFrameListener &listener) {
	if (std::find(held_.begin(), held_.end(), &listener) != held_.end()) {
		return true;
	}
	if (held_.empty()) {
		device_ = godot::RenderingServer::get_singleton()->get_rendering_device();
		if (device_ == nullptr) {
			return false;
		}
		start();
	}
	held_.push_back(&listener);
	listeners_.add(&listener);
	return true;
}

void MarkFeed::release(GpuFrameListener &listener) {
	if (std::erase(held_, &listener) == 0) {
		return;
	}
	listeners_.remove(&listener);
	if (held_.empty()) {
		stop();
	}
}

void MarkFeed::start() {
	queue_.clear();
	settled_ = false;
	profiling_ = false;
	waiting_ = false;
	lost_ = 0;
	own_mark_ = own_mark_of(++starts_);
	godot::RenderingServer::get_singleton()->connect(SIGNAL_PRE_DRAW, callable_mp_static(&MarkFeed::on_pre_draw));
}

void MarkFeed::stop() {
	godot::RenderingServer::get_singleton()->disconnect(SIGNAL_PRE_DRAW, callable_mp_static(&MarkFeed::on_pre_draw));
	if (profiling_) {
		profiling_ = false;
		godot::EngineDebugger::get_singleton()->profiler_enable(VISUAL_PROFILER, false);
	}
}

void MarkFeed::shut_down() {
	if (!held_.empty()) {
		for (GpuFrameListener *listener : held_) {
			listeners_.remove(listener);
		}
		held_.clear();
		stop();
	}
	if (asked_) {
		// A call still on its way would run code that is gone.
		godot::RenderingServer::get_singleton()->force_sync();
		asked_ = false;
	}
	queue_.clear();
	frame_ = {};
	reading_ = {};
	own_mark_ = godot::String();
	written_mark_ = godot::String();
	marked_start_ = 0;
	device_ = nullptr;
}

void MarkFeed::on_pre_draw() {
	shared().frame_drawn();
}

void MarkFeed::frame_drawn() {
	// Asked before the frame draws: the device has moved to this frame's place and read back what that place held, so
	// each frame drawn gives its marks once.
	asked_ = true;
	godot::RenderingServer::get_singleton()->call_on_render_thread(logic::headset_unused() ?
					callable_mp_static(&MarkFeed::read_unused_on_render_thread) :
					callable_mp_static(&MarkFeed::read_on_render_thread));
	while (!held_.empty() && queue_.pop(frame_)) {
		if (!take_own_mark(frame_)) {
			if (++lost_ == LOST_IN_A_ROW) {
				lost_ = 0;
				listeners_.tell([](GpuFrameListener &listener) { listener.gpu_frames_lost(); });
			}
			continue;
		}
		lost_ = 0;
		settled_ = settled_ || settle(frame_);
		if (settled_) {
			listeners_.tell([this](GpuFrameListener &listener) { listener.gpu_frame(frame_); });
		}
	}
}

bool MarkFeed::take_own_mark(GpuFrame &frame) const {
	const auto own = std::find(frame.names.begin(), frame.names.end(), own_mark_);
	if (own == frame.names.end()) {
		return false;
	}
	// What a game marks before the frame is drawn comes before the feed's own mark, in the same frame.
	frame.start_nsec = frame.gpu_nsec.front();
	// The second mark, where there is one, is written right after the first.
	const auto after = own + 1;
	frame.measured = after == frame.names.end() || *after != UNUSED_MARK;
	const auto last = frame.measured ? after : after + 1;
	const auto first_time = frame.gpu_nsec.begin() + (own - frame.names.begin());
	frame.gpu_nsec.erase(first_time, first_time + (last - own));
	frame.names.erase(own, last);
	return true;
}

void MarkFeed::read_on_render_thread() {
	MarkFeed &feed = shared();
	godot::RenderingDevice &device = *feed.device_;
	GpuFrame &frame = feed.reading_;
	const std::uint32_t count = device.get_captured_timestamps_count();
	frame.number = ++feed.reads_;
	frame.names.resize(count);
	frame.gpu_nsec.resize(count);
	for (std::uint32_t index = 0; index < count; ++index) {
		frame.names[index] = device.get_captured_timestamp_name(index);
		frame.gpu_nsec[index] = device.get_captured_timestamp_gpu_time(index);
		if (frame.names[index] == feed.written_mark_) {
			frame.written_usec = static_cast<std::int64_t>(device.get_captured_timestamp_cpu_time(index));
		}
	}
	feed.queue_.push(frame);
	const std::uint64_t start = feed.starts_;
	if (feed.marked_start_ != start) {
		feed.marked_start_ = start;
		feed.written_mark_ = own_mark_of(start);
	}
	device.capture_timestamp(feed.written_mark_);
}

void MarkFeed::read_unused_on_render_thread() {
	read_on_render_thread();
	shared().device_->capture_timestamp(UNUSED_MARK);
}

bool MarkFeed::settle(const GpuFrame &frame) {
	const auto opens = [](const godot::String &name) { return name == FRAME_BEGIN; };
	if (std::any_of(frame.names.begin(), frame.names.end(), opens)) {
		return true;
	}
	if (waiting_) {
		return --settling_ <= 0;
	}
	// The frame was drawn since the feed started, so the engine does not profile, or began to only just now.
	godot::EngineDebugger *debugger = godot::EngineDebugger::get_singleton();
	if (!debugger->is_active() || !debugger->has_profiler(VISUAL_PROFILER)) {
		return true;
	}
	if (!debugger->is_profiling(VISUAL_PROFILER)) {
		debugger->profiler_enable(VISUAL_PROFILER, true);
		profiling_ = true;
	}
	waiting_ = true;
	settling_ = SETTLING_FRAMES;
	return false;
}

} // namespace gubbins::gpu_passes
