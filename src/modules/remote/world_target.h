#pragma once

#include <optional>
#include <string>

#include <godot_cpp/variant/vector2.hpp>

namespace godot {
class Node;
class Window;
} // namespace godot

namespace gubbins::remote {

/// Where the mouse meets a node of the game's world, a Node2D or a Node3D.
struct WorldAim {
	/// In the main window. Set too where something is in front of the node, for the end of a drag.
	std::optional<godot::Vector2> point;
	/// Why a click there does not reach the node, or empty.
	std::string problem;
	/// What the mouse meets there, for the answer.
	std::string note;
};

/// Looks as the engine's picking does, and as a script does that sends its own ray. Only at the start of a physics step:
/// with physics on a thread of its own, there is nothing to ask at another time.
WorldAim aim_at_world(godot::Node &target, const godot::Window &root);

} // namespace gubbins::remote
