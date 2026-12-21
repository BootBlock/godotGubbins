#include "modules/capture/scope_sight.h"

#include <algorithm>

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/visual_instance3d.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/projection.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace gubbins::capture {

namespace {

constexpr std::array<godot::Projection::Planes, 6> FRUSTUM{ godot::Projection::PLANE_NEAR,
	godot::Projection::PLANE_FAR, godot::Projection::PLANE_LEFT, godot::Projection::PLANE_TOP,
	godot::Projection::PLANE_RIGHT, godot::Projection::PLANE_BOTTOM };

} // namespace

bool ScopeSight::is_freed(std::uint64_t subject) {
	return godot::gdextension_interface::object_get_instance_from_id(subject) == nullptr;
}

void ScopeSight::next_frame() {
	sights_.clear();
	view_count_ = 0;
}

Sight ScopeSight::of(std::uint64_t subject) {
	const FrameTable<Sight>::Inserted found = sights_.insert(FrameKey{ subject, 0 });
	if (found.value == nullptr) {
		overflowed_ = true;
		return Sight::UNKNOWN;
	}
	if (found.added) {
		*found.value = judge(subject);
	}
	return *found.value;
}

Sight ScopeSight::judge(std::uint64_t subject) {
	if (is_freed(subject)) {
		return Sight::UNSEEN;
	}
	if (godot::ObjectID(subject).is_ref_counted()) {
		// No node, and another thread may let its last reference go at any time: it is never touched.
		return Sight::UNKNOWN;
	}
	godot::Node *node = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(subject));
	if (node == nullptr) {
		return Sight::UNKNOWN;
	}
	if (!node->is_inside_tree()) {
		return Sight::UNSEEN;
	}
	if (godot::Node3D *node_3d = godot::Object::cast_to<godot::Node3D>(node)) {
		return judge_3d(*node_3d);
	}
	if (const godot::CanvasItem *item = godot::Object::cast_to<godot::CanvasItem>(node)) {
		return judge_2d(*item);
	}
	return Sight::UNKNOWN;
}

Sight ScopeSight::judge_3d(godot::Node3D &node) {
	if (!node.is_visible_in_tree()) {
		return Sight::UNSEEN;
	}
	const View *view = view_of(node);
	if (view == nullptr) {
		return Sight::UNKNOWN;
	}
	// The node and its descendants, nearest first, until one drawn is in view.
	std::array<godot::Node *, MAX_LOOKED> nodes{};
	nodes[0] = &node;
	std::size_t count = 1;
	bool draws = false;
	bool cut_short = false;
	for (std::size_t at = 0; at < count; ++at) {
		if (const godot::VisualInstance3D *visual = godot::Object::cast_to<godot::VisualInstance3D>(nodes[at])) {
			draws = true;
			if (visual->is_visible_in_tree() && draws_in(*visual, *view)) {
				return Sight::SEEN;
			}
		}
		if (godot::Object::cast_to<godot::Viewport>(nodes[at]) != nullptr) {
			continue; // What it holds is drawn in a view of its own.
		}
		const std::int32_t children = nodes[at]->get_child_count();
		for (std::int32_t child = 0; child < children; ++child) {
			if (count == nodes.size()) {
				cut_short = true;
				break;
			}
			nodes[count++] = nodes[at]->get_child(child);
		}
	}
	if (cut_short) {
		return Sight::UNKNOWN;
	}
	if (draws) {
		return Sight::UNSEEN;
	}
	const godot::Vector3 origin = node.get_global_transform().origin;
	return std::any_of(view->planes.begin(), view->planes.end(),
				   [&origin](const godot::Plane &plane) { return plane.is_point_over(origin); }) ?
			Sight::UNSEEN :
			Sight::SEEN;
}

Sight ScopeSight::judge_2d(const godot::CanvasItem &item) {
	if (!item.is_visible_in_tree()) {
		return Sight::UNSEEN;
	}
	const godot::Rect2 view = item.get_viewport_rect();
	const godot::Transform2D place = item.get_global_transform_with_canvas();
	const godot::Control *control = godot::Object::cast_to<godot::Control>(&item);
	const bool seen = control != nullptr ?
			view.intersects(place.xform(godot::Rect2(godot::Vector2(), control->get_size())), true) :
			view.has_point(place.get_origin());
	return seen ? Sight::SEEN : Sight::UNSEEN;
}

const ScopeSight::View *ScopeSight::view_of(const godot::Node &node) {
	const godot::Viewport *viewport = node.get_viewport();
	if (viewport == nullptr) {
		return nullptr;
	}
	const std::uint64_t id = viewport->get_instance_id();
	for (std::size_t index = 0; index < view_count_; ++index) {
		if (views_[index].viewport == id) {
			return views_[index].has_camera ? &views_[index] : nullptr;
		}
	}
	if (view_count_ < views_.size()) {
		++view_count_;
	}
	View &view = views_[view_count_ - 1];
	view.viewport = id;
	const godot::Camera3D *camera = viewport->get_camera_3d();
	view.has_camera = camera != nullptr;
	if (camera == nullptr) {
		return nullptr;
	}
	const godot::Projection projection = camera->get_camera_projection();
	const godot::Transform3D place = camera->get_camera_transform();
	view.eye = place.origin;
	for (std::size_t index = 0; index < FRUSTUM.size(); ++index) {
		view.planes[index] = place.xform(projection.get_projection_plane(FRUSTUM[index]));
	}
	return &view;
}

bool ScopeSight::draws_in(const godot::VisualInstance3D &visual, const View &view) {
	const godot::GeometryInstance3D *geometry = godot::Object::cast_to<godot::GeometryInstance3D>(&visual);
	godot::AABB box = visual.get_aabb();
	if (geometry != nullptr) {
		const godot::AABB custom = geometry->get_custom_aabb();
		if (custom != godot::AABB()) {
			box = custom; // What the renderer culls it by.
		}
	}
	box = visual.get_global_transform().xform(box);
	const godot::Vector3 half = box.size * 0.5F;
	const godot::Vector3 centre = box.position + half;
	for (const godot::Plane &plane : view.planes) {
		if (plane.distance_to(centre) > plane.normal.abs().dot(half)) {
			return false; // Wholly outside this plane.
		}
	}
	if (geometry == nullptr) {
		return true;
	}
	const float range = geometry->get_visibility_range_end();
	return !(range > 0.0F) || view.eye.distance_to(centre) <= range + geometry->get_visibility_range_end_margin();
}

} // namespace gubbins::capture
