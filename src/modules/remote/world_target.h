#pragma once

#include <optional>
#include <string>

#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {
class Node;
class Window;
} // namespace godot

namespace gubbins::remote {

/// A place on a node, which moves with it.
struct WorldSpot {
	/// In the space of the node. A Node2D has no `z`.
	godot::Vector3 place;
	bool is_known = false;
};

/// Where the mouse meets a node of the game's world, a Node2D or a Node3D.
struct WorldAim {
	/// In the main window. Set too where something is in front of the node, for the end of a drag.
	std::optional<godot::Vector2> point;
	/// Why a click there does not reach the node, or empty.
	std::string problem;
	/// What the mouse meets there, for the answer.
	std::string note;
	/// What `point` shows of the node.
	WorldSpot spot;
};

/// Looks as the engine's picking does, and as a script does that sends its own ray. Only at the start of a physics step:
/// with physics on a thread of its own, there is nothing to ask at another time. With `wanted`, a point of the main window, it
/// chooses none itself and says what is there.
WorldAim aim_at_world(godot::Node &target, const godot::Window &root, const std::optional<godot::Vector2> &wanted = std::nullopt);

/// Where `spot` of `target` is in the main window now, or the reason in `problem` why nobody sees it.
std::optional<godot::Vector2> point_of_spot(const godot::Node &target, const WorldSpot &spot, const godot::Window &root, std::string &problem);

} // namespace gubbins::remote
