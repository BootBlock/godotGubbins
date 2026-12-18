#include "core/gubbins_census.h"

#include <cstddef>
#include <limits>

#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/voxel_gi.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"

namespace gubbins {

namespace {

const char *const SIGNAL_PROCESS = "process_frame";

/// A budget no walk reaches: the whole walk in one go.
constexpr int64_t WHOLE_WALK = std::numeric_limits<int64_t>::max();

} // namespace

void GubbinsCensus::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("is_running"), &GubbinsCensus::is_running);
	ClassDB::bind_method(D_METHOD("get_count", "count"), &GubbinsCensus::get_count);
	ClassDB::bind_method(D_METHOD("get_walks"), &GubbinsCensus::get_walks);
	ClassDB::bind_method(D_METHOD("walk_now"), &GubbinsCensus::walk_now);

	BIND_ENUM_CONSTANT(COUNT_PROCESSING);
	BIND_ENUM_CONSTANT(COUNT_PHYSICS_PROCESSING);
	BIND_ENUM_CONSTANT(COUNT_SHADOW_LIGHTS);
	BIND_ENUM_CONSTANT(COUNT_VOXEL_GI);
	BIND_ENUM_CONSTANT(COUNT_MAX);
	BIND_CONSTANT(WALK_INTERVAL_USEC);
	BIND_CONSTANT(NODES_PER_FRAME);
}

GubbinsCensus::GubbinsCensus() {
	published_.fill(-1);
}

GubbinsCensus::~GubbinsCensus() {
	stop();
}

int64_t GubbinsCensus::get_count(Count count) const {
	ERR_FAIL_INDEX_V(static_cast<int>(count), static_cast<int>(COUNT_MAX), -1);
	return published_[static_cast<std::size_t>(count)];
}

double GubbinsCensus::count(Count count) const {
	const int64_t value = get_count(count);
	return value < 0 ? std::numeric_limits<double>::quiet_NaN() : static_cast<double>(value);
}

void GubbinsCensus::start() {
	stop();
	godot::SceneTree *tree = running_tree();
	ERR_FAIL_NULL_MSG(tree, "GubbinsCensus: there is no running SceneTree to count.");
	tree->connect(SIGNAL_PROCESS, callable_mp(this, &GubbinsCensus::on_process));
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	clock_.reset();
	running_ = true;
}

void GubbinsCensus::stop() {
	if (running_) {
		if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
			tree->disconnect(SIGNAL_PROCESS, callable_mp(this, &GubbinsCensus::on_process));
		}
		tree_id_ = godot::ObjectID();
		running_ = false;
	}
	walking_ = false;
	pending_.clear();
	visited_.clear();
	published_.fill(-1);
	walks_ = 0;
}

void GubbinsCensus::on_process() {
	if (!walking_) {
		if (!clock_.due(static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()))) {
			return;
		}
		begin_walk();
	}
	step(NODES_PER_FRAME);
}

void GubbinsCensus::walk_now() {
	begin_walk();
	step(WHOLE_WALK);
}

void GubbinsCensus::begin_walk() {
	counting_.fill(0);
	pending_.clear();
	visited_.clear();
	const godot::SceneTree *tree = running_tree();
	if (tree != nullptr && tree->get_root() != nullptr) {
		pending_.push_back(godot::ObjectID(tree->get_root()->get_instance_id()));
	}
	walking_ = true;
}

void GubbinsCensus::step(int64_t budget) {
	for (int64_t visited = 0; visited < budget && !pending_.empty(); ++visited) {
		const godot::ObjectID id = pending_.back();
		pending_.pop_back();
		const godot::Node *node = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(id));
		// A node freed, or taken out of the tree, since it was queued is passed over with its subtree (out of the
		// tree, a light still says it is visible); one moved under a parent still queued is reached twice, and
		// counted once.
		if (node == nullptr || !node->is_inside_tree() || !visited_.insert(static_cast<std::uint64_t>(id))) {
			continue;
		}
		const int32_t children = node->get_child_count(true);
		for (int32_t index = 0; index < children; ++index) {
			pending_.push_back(godot::ObjectID(node->get_child(index, true)->get_instance_id()));
		}
		const bool processing = node->is_processing();
		const bool physics_processing = node->is_physics_processing();
		if ((processing || physics_processing) && node->can_process()) {
			++counting_[COUNT_PROCESSING];
			if (physics_processing) {
				++counting_[COUNT_PHYSICS_PROCESSING];
			}
		}
		if (const godot::Light3D *light = godot::Object::cast_to<godot::Light3D>(node)) {
			if (light->has_shadow() && light->is_visible_in_tree()) {
				++counting_[COUNT_SHADOW_LIGHTS];
			}
		} else if (const godot::VoxelGI *volume = godot::Object::cast_to<godot::VoxelGI>(node)) {
			if (volume->is_visible_in_tree()) {
				++counting_[COUNT_VOXEL_GI];
			}
		}
	}
	if (pending_.empty() && walking_) {
		published_ = counting_;
		walking_ = false;
		++walks_;
	}
}

} // namespace gubbins
