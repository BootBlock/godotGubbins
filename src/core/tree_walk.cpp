#include "core/tree_walk.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>

#include "core/running_tree.h"

namespace gubbins {

void TreeWalk::begin() {
	clear();
	const godot::SceneTree *tree = running_tree();
	if (tree != nullptr && tree->get_root() != nullptr) {
		pending_.push_back(godot::ObjectID(tree->get_root()->get_instance_id()));
	}
	under_way_ = true;
}

void TreeWalk::clear() {
	pending_.clear();
	visited_.clear();
	under_way_ = false;
}

const godot::Node *TreeWalk::next() {
	const godot::ObjectID id = pending_.back();
	pending_.pop_back();
	const godot::Node *node = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(id));
	// A node freed, or taken out of the tree, since it was queued is passed over with its subtree (out of the tree, a
	// light still says it is visible); one moved under a parent still queued is reached twice, and visited once.
	if (node == nullptr || !node->is_inside_tree() || !visited_.insert(static_cast<std::uint64_t>(id))) {
		return nullptr;
	}
	const int32_t children = node->get_child_count(true);
	for (int32_t index = 0; index < children; ++index) {
		pending_.push_back(godot::ObjectID(node->get_child(index, true)->get_instance_id()));
	}
	return node;
}

} // namespace gubbins
