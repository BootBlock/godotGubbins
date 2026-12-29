#pragma once

#include <optional>
#include <string>

#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "modules/remote/world_target.h"

namespace godot {
class Node;
class Window;
} // namespace godot

namespace gubbins::remote {

/// What a call names: a point of the view, or a node by its path.
struct InputPlace {
	std::optional<godot::Vector2> point;
	std::string path;
};

/// Where that is now, before the mouse moves.
struct Aim {
	/// In the main window, and inside its view. Set too where something is in front of the node.
	std::optional<godot::Vector2> point;
	/// Why a click does not reach it, or empty.
	std::string problem;
	/// What the mouse meets in the game's world.
	std::string note;
	/// None for a point.
	godot::ObjectID target;
	bool is_in_world = false;
	WorldSpot spot;
};

Aim aim_at(const InputPlace &place, const godot::Window &root);
/// The same for a node of the world that was found before and moves since, without a new look at what is in front of it.
void follow(Aim &aim, const godot::Window &root);

/// The node of `aim`, or null where a script freed it or took it out of the tree.
godot::Node *target_of(const Aim &aim);

/// `point` of the main window in the pixels of its view.
godot::Vector2 in_view(const godot::Vector2 &point, const godot::Window &root);

/// The same for the answer.
std::string place_text(const godot::Vector2 &point, const godot::Window &root);

} // namespace gubbins::remote
