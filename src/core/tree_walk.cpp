#include "core/tree_walk.h"

#include <limits>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>

#include "core/running_tree.h"

namespace gubbins {

void TreeWalk::begin() {
	const godot::SceneTree *tree = running_tree();
	const godot::Node *root = tree == nullptr ? nullptr : tree->get_root();
	begin(root == nullptr ? godot::ObjectID() : godot::ObjectID(root->get_instance_id()), std::numeric_limits<std::int32_t>::max());
}

void TreeWalk::begin(godot::ObjectID start, std::int32_t most_depth) {
	clear();
	if (start.is_valid()) {
		pending_.push_back({ start, 0 });
	}
	most_depth_ = most_depth;
	under_way_ = true;
}

void TreeWalk::clear() {
	pending_.clear();
	visited_.clear();
	under_way_ = false;
}

const godot::Node *TreeWalk::next() {
	const auto [id, depth] = pending_.back();
	pending_.pop_back();
	const godot::Node *node = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(id));
	// A node freed, or taken out of the tree, since it was queued is passed over with its subtree (out of the tree, a
	// light still says it is visible); one moved under a parent still queued is reached twice, and visited once.
	if (node == nullptr || !node->is_inside_tree() || !visited_.insert(static_cast<std::uint64_t>(id))) {
		return nullptr;
	}
	depth_ = depth;
	// The last one first, because the walk takes from the end.
	for (std::int32_t index = depth < most_depth_ ? node->get_child_count(true) : 0; index-- > 0;) {
		pending_.push_back({ godot::ObjectID(node->get_child(index, true)->get_instance_id()), depth + 1 });
	}
	return node;
}

} // namespace gubbins
