#include "core/gubbins_sampler.h"

#include <algorithm>
#include <vector>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"

namespace gubbins {

namespace {

const char *const SIGNAL_PHYSICS = "physics_frame";
const char *const SIGNAL_PROCESS = "process_frame";
const char *const SIGNAL_PRE_DRAW = "frame_pre_draw";
const char *const SIGNAL_POST_DRAW = "frame_post_draw";
const char *const SIGNAL_FRAME_TIMED = "frame_timed";

int64_t now_usec() {
	return static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

} // namespace

void GubbinsSampler::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("is_running"), &GubbinsSampler::is_running);
	ClassDB::bind_method(D_METHOD("mark", "kind", "usec"), &GubbinsSampler::mark);
	ClassDB::bind_method(D_METHOD("get_frames_timed"), &GubbinsSampler::get_frames_timed);
	ClassDB::bind_method(D_METHOD("get_last", "part"), &GubbinsSampler::get_last);
	ClassDB::bind_method(D_METHOD("get_mean", "part"), &GubbinsSampler::get_mean);
	ClassDB::bind_method(D_METHOD("get_worst", "part"), &GubbinsSampler::get_worst);
	ClassDB::bind_method(D_METHOD("get_percentile", "part", "share"), &GubbinsSampler::get_percentile);
	ClassDB::bind_method(D_METHOD("get_low", "part", "share"), &GubbinsSampler::get_low);
	ClassDB::bind_method(D_METHOD("get_history", "part"), &GubbinsSampler::get_history);
	ClassDB::bind_method(D_METHOD("attach_run", "part", "run"), &GubbinsSampler::attach_run);
	ClassDB::bind_method(D_METHOD("detach_run", "run"), &GubbinsSampler::detach_run);
	ClassDB::bind_method(D_METHOD("clear"), &GubbinsSampler::clear);

	ADD_SIGNAL(godot::MethodInfo(SIGNAL_FRAME_TIMED));

	BIND_ENUM_CONSTANT(PART_FRAME);
	BIND_ENUM_CONSTANT(PART_PHYSICS);
	BIND_ENUM_CONSTANT(PART_PROCESS);
	BIND_ENUM_CONSTANT(PART_DRAW);
	BIND_ENUM_CONSTANT(PART_WORK);
	BIND_ENUM_CONSTANT(PART_MAX);
	BIND_ENUM_CONSTANT(MARK_PHYSICS);
	BIND_ENUM_CONSTANT(MARK_PROCESS);
	BIND_ENUM_CONSTANT(MARK_PRE_DRAW);
	BIND_ENUM_CONSTANT(MARK_POST_DRAW);
	BIND_CONSTANT(HISTORY_FRAMES);
	BIND_CONSTANT(WINDOW_FRAMES);
}

GubbinsSampler::GubbinsSampler() = default;

double GubbinsSampler::part_of(const logic::FrameParts &frame, Part part) {
	switch (part) {
		case PART_FRAME:
			return frame.frame_ms;
		case PART_PHYSICS:
			return frame.physics_ms;
		case PART_PROCESS:
			return frame.process_ms;
		case PART_DRAW:
			return frame.draw_ms;
		case PART_WORK:
		case PART_MAX:
			break;
	}
	return frame.work_ms;
}

GubbinsSampler::~GubbinsSampler() {
	stop();
}

void GubbinsSampler::start() {
	stop();
	godot::SceneTree *tree = running_tree();
	ERR_FAIL_NULL_MSG(tree, "GubbinsSampler: there is no running SceneTree to time.");
	tree->connect(SIGNAL_PHYSICS, callable_mp(this, &GubbinsSampler::on_physics));
	tree->connect(SIGNAL_PROCESS, callable_mp(this, &GubbinsSampler::on_process));
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->connect(SIGNAL_PRE_DRAW, callable_mp(this, &GubbinsSampler::on_pre_draw));
	server->connect(SIGNAL_POST_DRAW, callable_mp(this, &GubbinsSampler::on_post_draw));
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	running_ = true;
}

void GubbinsSampler::stop() {
	if (!running_) {
		return;
	}
	if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
		tree->disconnect(SIGNAL_PHYSICS, callable_mp(this, &GubbinsSampler::on_physics));
		tree->disconnect(SIGNAL_PROCESS, callable_mp(this, &GubbinsSampler::on_process));
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->disconnect(SIGNAL_PRE_DRAW, callable_mp(this, &GubbinsSampler::on_pre_draw));
	server->disconnect(SIGNAL_POST_DRAW, callable_mp(this, &GubbinsSampler::on_post_draw));
	tree_id_ = godot::ObjectID();
	running_ = false;
	split_.reset();
}

void GubbinsSampler::on_physics() {
	mark(MARK_PHYSICS, now_usec());
}

void GubbinsSampler::on_process() {
	mark(MARK_PROCESS, now_usec());
}

void GubbinsSampler::on_pre_draw() {
	mark(MARK_PRE_DRAW, now_usec());
}

void GubbinsSampler::on_post_draw() {
	mark(MARK_POST_DRAW, now_usec());
}

void GubbinsSampler::mark(Mark kind, int64_t usec) {
	ERR_FAIL_INDEX(static_cast<int>(kind), 4);
	if (split_.mark(static_cast<logic::FrameSplit::Mark>(kind), usec)) {
		record(split_.last());
		tell_listeners();
		emit_signal(SIGNAL_FRAME_TIMED);
	}
}

void GubbinsSampler::record(const logic::FrameParts &frame) {
	for (std::size_t index = 0; index < parts_.size(); ++index) {
		const float value = static_cast<float>(part_of(frame, static_cast<Part>(index)));
		parts_[index].history.push(value);
		parts_[index].rolling.push(value);
	}
	for (const AttachedRun &attached : runs_) {
		attached.run->run().add(static_cast<float>(part_of(frame, attached.part)));
	}
	totals_.add(frame);
	++frames_timed_;
}

double GubbinsSampler::get_last(Part part) const {
	ERR_FAIL_INDEX_V(static_cast<int>(part), PART_MAX, 0.0);
	return part_of(split_.last(), part);
}

double GubbinsSampler::get_mean(Part part) const {
	ERR_FAIL_INDEX_V(static_cast<int>(part), PART_MAX, 0.0);
	return figures(part).rolling.mean();
}

double GubbinsSampler::get_worst(Part part) const {
	ERR_FAIL_INDEX_V(static_cast<int>(part), PART_MAX, 0.0);
	return figures(part).rolling.worst();
}

double GubbinsSampler::get_percentile(Part part, double share) const {
	ERR_FAIL_INDEX_V(static_cast<int>(part), PART_MAX, 0.0);
	return figures(part).rolling.percentile(share);
}

double GubbinsSampler::get_low(Part part, double share) const {
	ERR_FAIL_INDEX_V(static_cast<int>(part), PART_MAX, 0.0);
	return figures(part).rolling.low(share);
}

godot::PackedFloat32Array GubbinsSampler::get_history(Part part) const {
	godot::PackedFloat32Array samples;
	ERR_FAIL_INDEX_V(static_cast<int>(part), PART_MAX, samples);
	const logic::FixedRing &ring = figures(part).history;
	samples.resize(static_cast<int64_t>(ring.count()));
	ring.copy_to(samples.ptrw());
	return samples;
}

void GubbinsSampler::attach_run(Part part, const godot::Ref<GubbinsRunStats> &run) {
	ERR_FAIL_INDEX(static_cast<int>(part), PART_MAX);
	ERR_FAIL_COND_MSG(run.is_null(), "GubbinsSampler.attach_run: no run given.");
	runs_.push_back(AttachedRun{ part, run });
}

void GubbinsSampler::detach_run(const godot::Ref<GubbinsRunStats> &run) {
	std::erase_if(runs_, [&run](const AttachedRun &attached) { return attached.run == run; });
}

void GubbinsSampler::add_frame_listener(FrameListener *listener) {
	ERR_FAIL_NULL(listener);
	if (std::find(listeners_.begin(), listeners_.end(), listener) == listeners_.end()) {
		listeners_.push_back(listener);
	}
}

void GubbinsSampler::remove_frame_listener(FrameListener *listener) {
	const auto found = std::find(listeners_.begin(), listeners_.end(), listener);
	if (found == listeners_.end()) {
		return;
	}
	if (telling_listeners_) {
		*found = nullptr;
	} else {
		listeners_.erase(found);
	}
}

void GubbinsSampler::tell_listeners() {
	if (listeners_.empty()) {
		return;
	}
	telling_listeners_ = true;
	// By index, so a listener added meanwhile is told of this frame too and a removal never moves one.
	for (std::size_t index = 0; index < listeners_.size(); ++index) {
		if (FrameListener *listener = listeners_[index]) {
			listener->frame_timed(split_.last(), split_.last_marks());
		}
	}
	telling_listeners_ = false;
	std::erase(listeners_, nullptr);
}

void GubbinsSampler::clear() {
	for (PartFigures &figures : parts_) {
		figures.history.clear();
		figures.rolling.clear();
	}
	frames_timed_ = 0;
}

} // namespace gubbins
