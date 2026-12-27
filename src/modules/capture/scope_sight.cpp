#include "modules/capture/scope_sight.h"

#include <algorithm>

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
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
		return node_3d->is_visible_in_tree() ? judge_shown(*node, node_3d, nullptr) : Sight::UNSEEN;
	}
	if (const godot::CanvasItem *item = godot::Object::cast_to<godot::CanvasItem>(node)) {
		return item->is_visible_in_tree() ? judge_shown(*node, nullptr, item) : Sight::UNSEEN;
	}
	return Sight::UNKNOWN;
}

Sight ScopeSight::judge_shown(godot::Node &node, const godot::Node3D *node_3d, const godot::CanvasItem *item) {
	// The node and its descendants, nearest first, until one drawn is in view.
	std::array<godot::Node *, MAX_LOOKED> nodes{};
	nodes[0] = &node;
	std::size_t count = 1;
	bool told = true;
	bool draws = false;
	bool draws_2d = false;
	for (std::size_t at = 0; at < count; ++at) {
		godot::Node &looked = *nodes[at];
		godot::CanvasItem *canvas_item = nullptr;
		Look look = Look::NOTHING;
		if (const godot::VisualInstance3D *visual = godot::Object::cast_to<godot::VisualInstance3D>(&looked)) {
			look = look_at(*visual);
		} else if ((canvas_item = godot::Object::cast_to<godot::CanvasItem>(&looked)) != nullptr) {
			look = canvas_.at(*canvas_item);
		}
		if (look == Look::SEEN) {
			return Sight::SEEN;
		}
		told = told && look != Look::UNTOLD;
		draws = draws || look != Look::NOTHING;
		draws_2d = draws_2d || (canvas_item != nullptr && look != Look::NOTHING);
		if (godot::Object::cast_to<godot::Viewport>(&looked) != nullptr) {
			continue; // What it holds is drawn in a view of its own.
		}
		const std::int32_t children = looked.get_child_count(true);
		for (std::int32_t child = 0; child < children; ++child) {
			if (count == nodes.size()) {
				told = false;
				break;
			}
			nodes[count++] = looked.get_child(child, true);
		}
	}
	if (!told) {
		return Sight::UNKNOWN;
	}
	if (!draws) {
		return judge_origin(node, node_3d, item);
	}
	return draws_2d && canvas_.drawn_elsewhere(node) ? Sight::UNKNOWN : Sight::UNSEEN;
}

Sight ScopeSight::judge_origin(const godot::Node &node, const godot::Node3D *node_3d, const godot::CanvasItem *item) {
	if (node_3d != nullptr) {
		const View *view = view_of(node);
		if (view == nullptr) {
			return Sight::UNKNOWN;
		}
		const godot::Vector3 origin = node_3d->get_global_transform().origin;
		return std::any_of(view->planes.begin(), view->planes.end(),
					   [&origin](const godot::Plane &plane) { return plane.is_point_over(origin); }) ?
				Sight::UNSEEN :
				Sight::SEEN;
	}
	if (item->get_viewport_rect().has_point(item->get_global_transform_with_canvas().get_origin())) {
		return Sight::SEEN;
	}
	return canvas_.drawn_elsewhere(node) ? Sight::UNKNOWN : Sight::UNSEEN;
}

Look ScopeSight::look_at(const godot::VisualInstance3D &visual) {
	if (!visual.is_visible_in_tree()) {
		return Look::OUT_OF_VIEW;
	}
	const View *view = view_of(visual);
	if (view == nullptr) {
		return Look::UNTOLD;
	}
	return draws_in(visual, *view) ? Look::SEEN : Look::OUT_OF_VIEW;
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
