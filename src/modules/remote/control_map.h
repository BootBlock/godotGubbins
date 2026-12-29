#pragma once

#include <vector>

#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace godot {
class CanvasItem;
class Control;
class Node;
class Viewport;
} // namespace godot

namespace gubbins::remote {

/// Which control of a view is at a point, without a movement of the mouse, which the game would see. It looks in the order of
/// the engine. A control whose class has a hit area of its own in C++, such as the click mask of a TextureButton, counts with
/// its whole rectangle: nobody outside the engine can ask for that area.
class ControlMap {
public:
	/// Until a script of the game runs: it may free what this keeps.
	explicit ControlMap(const godot::Viewport &view);

	/// The control in front at `point` of the view, or null.
	godot::Control *at(const godot::Vector2 &point) const;

	/// Whether `control` would be at `point` of its view if nothing lay over it: the point is in it, and nothing that holds it cuts it off there.
	static bool shows(godot::Control &control, const godot::Vector2 &point);

private:
	struct Top {
		godot::Control *control = nullptr;
		int layer = 0;
		/// From what holds it to the view.
		godot::Transform2D outer;
	};

	void collect(const godot::Node &node, bool is_in_control);
	static godot::Control *find(godot::CanvasItem &item, const godot::Vector2 &point, const godot::Transform2D &outer);

	/// The controls that no other one holds, the last one in front.
	std::vector<Top> tops_;
};

} // namespace gubbins::remote
