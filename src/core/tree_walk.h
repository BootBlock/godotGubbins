#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object_id.hpp>

#include "core/logic/id_set.h"

namespace gubbins {

/// A walk of every node in the scene tree, internal children included, that its owner spreads over frames. A node comes
/// before its children, and they come in their order.
///
/// A node added, removed or moved while a walk is under way may be visited or missed by that walk, never visited twice:
/// the walk keeps the ids it has visited (in a set it clears and reuses, so a walk allocates only when the tree has
/// grown past every walk before it) and passes over a node no longer in the tree.
class TreeWalk {
public:
	/// Starts a walk at the tree's root, in place of any under way. With no scene tree, it ends at its first step.
	void begin();
	/// Starts a walk of `start` and what is under it, `most_depth` levels down, in place of any under way.
	void begin(godot::ObjectID start, std::int32_t most_depth);
	/// Drops the walk under way.
	void clear();
	bool under_way() const { return under_way_; }
	/// How many levels the node that `visit` has is below the start.
	std::int32_t depth() const { return depth_; }

	/// Goes on with the walk until it has done `budget` work, and answers whether it ended the walk. A node costs 1, and
	/// what `visit(node)` returns on top of it: 0 for a glance. At least one node is visited, however much it costs.
	template <typename Visit>
	bool step(std::int64_t budget, Visit &&visit) {
		if (!under_way_) {
			return false;
		}
		while (budget > 0 && !pending_.empty()) {
			--budget;
			if (const godot::Node *node = next()) {
				budget -= visit(*node);
			}
		}
		under_way_ = !pending_.empty();
		return !under_way_;
	}

private:
	/// Takes the next node, with its children queued, or null for one to pass over.
	const godot::Node *next();

	/// The nodes still to visit, by id, so a node freed while a walk is under way is passed over, never touched.
	struct Pending {
		godot::ObjectID id;
		std::int32_t depth = 0;
	};
	std::vector<Pending> pending_;
	/// The nodes the walk under way has visited.
	logic::IdSet visited_;
	std::int32_t most_depth_ = 0;
	std::int32_t depth_ = 0;
	bool under_way_ = false;
};

} // namespace gubbins
