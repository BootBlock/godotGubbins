#include "modules/remote/world_target.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <numeric>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/concave_polygon_shape3d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_point_query_parameters2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/polygon2d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shape2d.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/remote/control_map.h"
#include "modules/remote/input_target.h"

namespace gubbins::remote {

namespace {

/// The parts of one node that are looked at, each a shape or a mesh.
constexpr std::size_t MOST_PARTS = 64;
/// The points of one part, on each side of its middle.
constexpr int GRID = 4;
/// The bodies behind each other that a ray passes, because the mouse does not see them.
constexpr int MOST_PASSED = 64;
constexpr std::int64_t MOST_FACES = 64;
constexpr std::size_t MOST_NAMED = 3;
constexpr const char *NO_CAMERA = "its view has no Camera3D that is in use";

/// Part of a node as the view shows it.
struct Part {
	/// Points that lie on it as far as anybody can say without a look, and are in the view.
	std::vector<godot::Vector2> points;
	/// All of it.
	godot::Rect2 frame;
};

/// What the mouse meets at a point.
struct Met {
	/// What the engine tells of the click, and what a ray finds that a script sends for bodies alone.
	godot::Node *picked = nullptr;
	godot::Node *found = nullptr;
	godot::Vector3 picked_at;
	godot::Vector3 found_at;
};

/// `node` and all in it that is a `T` in the same view.
template <typename T>
std::vector<T *> parts_of(godot::Node &node, const char *type) {
	std::vector<T *> parts;
	if (auto *self = godot::Object::cast_to<T>(&node)) {
		parts.push_back(self);
	}
	const godot::TypedArray<godot::Node> inside = node.find_children("*", type, true, false);
	for (std::int64_t index = 0; index < inside.size() && parts.size() < MOST_PARTS; ++index) {
		auto *one = godot::Object::cast_to<T>(inside[index]);
		if (one != nullptr && one->get_viewport() == node.get_viewport()) {
			parts.push_back(one);
		}
	}
	return parts;
}

/// The body that `node` is a part of, such as that of a figure for its mesh.
template <typename T>
T *body_around(godot::Node &node) {
	godot::Node *one = node.get_parent();
	// A body holds nothing in another view.
	while (one != nullptr && godot::Object::cast_to<T>(one) == nullptr && godot::Object::cast_to<godot::Viewport>(one) == nullptr) {
		one = one->get_parent();
	}
	return godot::Object::cast_to<T>(one);
}

/// The first point of `parts` where `reaches` is true: what they give themselves, then a grid over each, from its middle out.
template <typename Reaches>
std::optional<godot::Vector2> first_point(const std::vector<Part> &parts, const godot::Rect2 &view, Reaches reaches) {
	for (const Part &part : parts) {
		const auto found = std::find_if(part.points.begin(), part.points.end(), reaches);
		if (found != part.points.end()) {
			return *found;
		}
	}
	for (const Part &part : parts) {
		const godot::Vector2 step = part.frame.size / static_cast<real_t>(2 * GRID + 1);
		for (int ring = 1; ring <= GRID; ++ring) {
			for (int x = -ring; x <= ring; ++x) {
				// Of the lines inside the ring, only the two ends belong to it.
				for (int y = -ring; y <= ring; y += std::abs(x) == ring ? 1 : 2 * ring) {
					const godot::Vector2 point = part.frame.get_center() + step * godot::Vector2(static_cast<real_t>(x), static_cast<real_t>(y));
					if (view.has_point(point) && reaches(point)) {
						return point;
					}
				}
			}
		}
	}
	return std::nullopt;
}

/// The view of a Camera3D.
class View3D {
public:
	View3D(godot::Viewport &viewport, const godot::Camera3D &camera) :
			camera_(camera), view_(viewport.get_visible_rect()), space_(viewport.find_world_3d()->get_direct_space_state()) {}

	/// Where the view shows `place`, or why it does not.
	std::optional<godot::Vector2> point_of(const godot::Vector3 &place, std::string &problem) const {
		const godot::Transform3D eye = camera_.get_camera_transform();
		if (camera_.is_position_behind(place)) {
			problem = "it is behind the camera";
		} else if (-eye.xform_inv(place).z > camera_.get_far()) {
			problem = "it is farther away than the camera sees";
		} else if (const godot::Vector2 point = camera_.unproject_position(place); view_.has_point(point)) {
			return point;
		} else {
			problem = "it is outside the view of the camera, at " + point_text(point);
		}
		return std::nullopt;
	}

	Part part_of(const godot::AABB &box, const godot::Transform3D &transform, std::string &problem) const {
		Part part;
		add_point(part, transform.xform(box.get_center()), problem);
		bool is_first = true;
		for (int corner = 0; corner < 8; ++corner) {
			const godot::Vector3 place = transform.xform(box.get_endpoint(corner));
			if (camera_.is_position_behind(place)) {
				// It goes past the camera, so it can be anywhere.
				part.frame = view_;
				return part;
			}
			const godot::Vector2 point = camera_.unproject_position(place);
			part.frame = is_first ? godot::Rect2(point, godot::Vector2()) : part.frame.expand(point);
			is_first = false;
		}
		part.frame = part.frame.intersection(view_);
		return part;
	}

	void add_point(Part &part, const godot::Vector3 &place, std::string &problem) const {
		if (const auto point = point_of(place, problem)) {
			part.points.push_back(*point);
		}
	}

	/// What `point` shows as far away as `node` is.
	godot::Vector3 place_beside(const godot::Node3D &node, const godot::Vector2 &point) const {
		return camera_.project_position(point, static_cast<float>(-camera_.get_camera_transform().xform_inv(node.get_global_position()).z));
	}

	/// The first thing that the mouse picks at `point`, and the first body.
	Met met_at(const godot::Vector2 &point) const {
		if (space_ == nullptr) {
			return {};
		}
		const godot::Vector3 from = camera_.project_ray_origin(point);
		const godot::Ref<godot::PhysicsRayQueryParameters3D> ray = godot::PhysicsRayQueryParameters3D::create(from, from + camera_.project_ray_normal(point) * camera_.get_far());
		Met met;
		const godot::Dictionary body_hit = space_->intersect_ray(ray);
		met.found = godot::Object::cast_to<godot::Node>(body_hit.get("collider", godot::Variant()));
		met.found_at = body_hit.get("position", godot::Vector3());
		ray->set_collide_with_areas(true);
		godot::TypedArray<godot::RID> passed;
		for (int count = 0; count < MOST_PASSED; ++count) {
			const godot::Dictionary hit = space_->intersect_ray(ray);
			met.picked = godot::Object::cast_to<godot::Node>(hit.get("collider", godot::Variant()));
			met.picked_at = hit.get("position", godot::Vector3());
			auto *body = godot::Object::cast_to<godot::CollisionObject3D>(met.picked);
			if (body == nullptr || body->is_ray_pickable()) {
				break;
			}
			met.picked = nullptr;
			passed.push_back(hit["rid"]);
			ray->set_exclude(passed);
		}
		return met;
	}

private:
	const godot::Camera3D &camera_;
	const godot::Rect2 view_;
	godot::PhysicsDirectSpaceState3D *space_;
};

std::vector<Part> shapes_of(const View3D &view, const std::vector<godot::CollisionObject3D *> &bodies, std::string &problem) {
	std::vector<Part> parts;
	for (godot::CollisionObject3D *body : bodies) {
		const godot::PackedInt32Array owners = body->get_shape_owners();
		for (std::int64_t index = 0; index < owners.size(); ++index) {
			const auto owner = static_cast<std::uint32_t>(owners[index]);
			const std::int32_t count = body->is_shape_owner_disabled(owner) ? 0 : body->shape_owner_get_shape_count(owner);
			const godot::Transform3D transform = body->get_global_transform() * body->shape_owner_get_transform(owner);
			for (std::int32_t at = 0; at < count && parts.size() < MOST_PARTS; ++at) {
				const godot::Ref<godot::Shape3D> shape = body->shape_owner_get_shape(owner, at);
				const godot::Ref<godot::ArrayMesh> mesh = shape.is_null() ? godot::Ref<godot::ArrayMesh>() : shape->get_debug_mesh();
				if (mesh.is_null()) {
					continue;
				}
				Part part = view.part_of(mesh->get_aabb(), transform, problem);
				if (const auto *surface = godot::Object::cast_to<godot::ConcavePolygonShape3D>(shape.ptr())) {
					// The middle of a ring or of a room is in the air.
					const godot::PackedVector3Array faces = surface->get_faces();
					const std::int64_t triangles = faces.size() / 3;
					const std::int64_t stride = std::max<std::int64_t>(1, triangles / MOST_FACES);
					for (std::int64_t face = 0; face < triangles; face += stride) {
						std::string ignored;
						view.add_point(part, transform.xform((faces[face * 3] + faces[face * 3 + 1] + faces[face * 3 + 2]) / 3.0F), ignored);
					}
				}
				parts.push_back(std::move(part));
			}
		}
	}
	return parts;
}

std::string name_of(const godot::Node *node) {
	return node == nullptr ? "nothing" : node_text(*node);
}

/// Says of a node without a collision shape what was clicked instead.
const char *missing_shape(bool is_empty) {
	return is_empty ? ". It has no collision shape and draws nothing, so this is only its position" : ". It has no collision shape there";
}

/// Why the engine tells nobody of a click in this view, or empty.
std::string picking_fault(godot::Viewport &viewport) {
	if (!viewport.get_physics_object_picking()) {
		return ". physics_object_picking is off in its view, so `_input_event` gets nothing";
	}
	if (godot::Object::cast_to<godot::Window>(&viewport) != nullptr && godot::Input::get_singleton()->get_mouse_mode() == godot::Input::MOUSE_MODE_CAPTURED) {
		return ". The game has captured the mouse, so `_input_event` gets nothing";
	}
	return {};
}

/// What is where the view may show the edge of a node whose middle it does not show, or empty.
std::string front_text(const godot::Vector2 &point, const godot::Node *front) {
	return front == nullptr ? std::string() : ". A part of it may be at " + point_text(point) + ", but there is " + node_text(*front);
}

/// Whether `met` is `target`, a part of it, or the body that it is a part of.
bool belongs(godot::Node *met, godot::Node &target, godot::Node *around) {
	return met != nullptr && (met == &target || met == around || target.is_ancestor_of(met));
}

/// What a node of the 2D world draws, in its own space.
godot::Rect2 drawn_box(const godot::Node2D &node) {
	const auto *shape = godot::Object::cast_to<godot::Polygon2D>(&node);
	if (shape == nullptr || shape->get_polygon().is_empty()) {
		return godot::RenderingServer::get_singleton()->debug_canvas_item_get_rect(node.get_canvas_item());
	}
	// It draws a mesh, which has no size in a game without a window.
	const godot::PackedVector2Array corners = shape->get_polygon();
	return std::accumulate(corners.ptr(), corners.ptr() + corners.size(), godot::Rect2(corners[0], godot::Vector2()), [](const godot::Rect2 &box, const godot::Vector2 &corner) { return box.expand(corner); });
}

/// Whether the view shows the middle of one of `parts`, or a place that one gave itself.
bool is_any_seen(const std::vector<Part> &parts) {
	return std::any_of(parts.begin(), parts.end(), [](const Part &part) { return !part.points.empty(); });
}

/// Gives `aim` its point in the view, before the caller brings it into the window. With `wanted` it is that one.
void aim_in_3d(godot::Node3D &target, godot::Viewport &viewport, const std::optional<godot::Vector2> &wanted, WorldAim &aim) {
	const godot::Camera3D *camera = viewport.get_camera_3d();
	if (camera == nullptr) {
		aim.problem = NO_CAMERA;
		return;
	}
	const View3D view(viewport, *camera);
	const std::vector<godot::CollisionObject3D *> bodies = parts_of<godot::CollisionObject3D>(target, "CollisionObject3D");
	godot::Node *around = bodies.empty() ? body_around<godot::CollisionObject3D>(target) : nullptr;
	std::string problem;
	std::vector<Part> parts = shapes_of(view, bodies, problem);
	const bool has_shape = !parts.empty();
	if (!has_shape) {
		for (godot::GeometryInstance3D *drawn : parts_of<godot::GeometryInstance3D>(target, "GeometryInstance3D")) {
			if (drawn->is_visible_in_tree()) {
				parts.push_back(view.part_of(drawn->get_aabb(), drawn->get_global_transform(), problem));
			}
		}
	}
	const bool is_empty = parts.empty();
	if (is_empty) {
		Part &place = parts.emplace_back();
		view.add_point(place, target.get_global_position(), problem);
	}
	Met met;
	const ControlMap controls(viewport);
	std::optional<godot::Vector2> first_tried;
	const auto reaches = [&](const godot::Vector2 &point) {
		first_tried = first_tried.value_or(point);
		if (stops_mouse(controls.at(point)) != nullptr) {
			return false;
		}
		met = view.met_at(point);
		return belongs(met.picked, target, around) || belongs(met.found, target, around);
	};
	aim.point = !wanted.has_value() ? first_point(parts, viewport.get_visible_rect(), reaches) : reaches(*wanted) ? wanted : std::nullopt;
	if (!aim.point.has_value()) {
		if (!first_tried.has_value()) {
			aim.problem = problem;
			return;
		}
		if (!wanted.has_value() && !is_any_seen(parts)) {
			const godot::Control *control = stops_mouse(controls.at(*first_tried));
			met = view.met_at(*first_tried);
			aim.problem = problem + front_text(*first_tried, control != nullptr ? control : met.picked != nullptr ? met.picked : met.found);
			return;
		}
		aim.point = first_tried;
		aim.spot = { target.get_global_transform().affine_inverse().xform(view.place_beside(target, *aim.point)), true };
		met = view.met_at(*aim.point);
		godot::Node *front = met.picked != nullptr ? met.picked : met.found;
		if (has_shape && belongs(front, target, around)) {
			// Only controls are in the way, and the caller sees those itself.
			aim.note = node_text(target);
		} else if (has_shape && front != nullptr) {
			aim.problem = name_of(front) + " is in front of it";
		} else {
			aim.note = node_text(target) + (has_shape ? ". No ray finds its collision shape. Look at its collision_layer" : missing_shape(is_empty)) + ". A ray meets " + name_of(front);
		}
		return;
	}
	const bool is_picked = belongs(met.picked, target, around);
	aim.spot = { target.get_global_transform().affine_inverse().xform(is_picked ? met.picked_at : met.found_at), true };
	aim.note = name_of(is_picked ? met.picked : met.found);
	if (!is_picked) {
		auto *body = godot::Object::cast_to<godot::CollisionObject3D>(met.found);
		aim.note += body != nullptr && !body->is_ray_pickable() ? ". Its input_ray_pickable is off, so its `_input_event` gets nothing" : ". But `_input_event` goes to " + name_of(met.picked) + ", which is in front";
	} else if (met.found != met.picked && !belongs(met.found, target, around)) {
		aim.note += ". A ray for bodies alone meets " + name_of(met.found);
	}
	aim.note += picking_fault(viewport);
}

/// All that the mouse is over at `point`, in the canvas of `target`. In 2D nothing is in front of anything.
std::vector<godot::Node *> met_in_2d(godot::Node2D &target, godot::Viewport &viewport, const godot::Vector2 &point) {
	std::vector<godot::Node *> met;
	godot::PhysicsDirectSpaceState2D *space = viewport.find_world_2d()->get_direct_space_state();
	if (space == nullptr) {
		return met;
	}
	godot::Ref<godot::PhysicsPointQueryParameters2D> query;
	query.instantiate();
	query->set_position(target.get_canvas_transform().affine_inverse().xform(point));
	query->set_collide_with_areas(true);
	const godot::CanvasLayer *layer = target.get_canvas_layer_node();
	query->set_canvas_instance_id(layer == nullptr ? 0 : layer->get_instance_id());
	const godot::TypedArray<godot::Dictionary> hits = space->intersect_point(query);
	for (std::int64_t index = 0; index < hits.size(); ++index) {
		auto *node = godot::Object::cast_to<godot::Node>(godot::Dictionary(hits[index]).get("collider", godot::Variant()));
		if (node != nullptr && std::find(met.begin(), met.end(), node) == met.end()) {
			met.push_back(node);
		}
	}
	return met;
}

void aim_in_2d(godot::Node2D &target, godot::Viewport &viewport, const std::optional<godot::Vector2> &wanted, WorldAim &aim) {
	const godot::Rect2 view = viewport.get_visible_rect();
	std::string problem;
	std::vector<Part> parts;
	const auto add = [&](const godot::Rect2 &box, const godot::Transform2D &transform) {
		Part &part = parts.emplace_back();
		const godot::Vector2 middle = transform.xform(box.get_center());
		if (view.has_point(middle)) {
			part.points.push_back(middle);
		} else {
			problem = "it is outside the view, at " + point_text(middle);
		}
		part.frame = transform.xform(box).intersection(view);
	};
	const std::vector<godot::CollisionObject2D *> bodies = parts_of<godot::CollisionObject2D>(target, "CollisionObject2D");
	godot::Node *around = bodies.empty() ? body_around<godot::CollisionObject2D>(target) : nullptr;
	for (godot::CollisionObject2D *body : bodies) {
		const godot::PackedInt32Array owners = body->get_shape_owners();
		for (std::int64_t index = 0; index < owners.size(); ++index) {
			const auto owner = static_cast<std::uint32_t>(owners[index]);
			const std::int32_t count = body->is_shape_owner_disabled(owner) ? 0 : body->shape_owner_get_shape_count(owner);
			for (std::int32_t at = 0; at < count && parts.size() < MOST_PARTS; ++at) {
				if (const godot::Ref<godot::Shape2D> shape = body->shape_owner_get_shape(owner, at); shape.is_valid()) {
					add(shape->get_rect(), body->get_global_transform_with_canvas() * body->shape_owner_get_transform(owner));
				}
			}
		}
	}
	const bool has_shape = !parts.empty();
	if (!has_shape) {
		for (godot::Node2D *drawn : parts_of<godot::Node2D>(target, "Node2D")) {
			const godot::Rect2 box = drawn_box(*drawn);
			if (box.has_area() && drawn->is_visible_in_tree()) {
				add(box, drawn->get_global_transform_with_canvas());
			}
		}
	}
	const bool is_empty = parts.empty();
	if (is_empty) {
		add(godot::Rect2(), target.get_global_transform_with_canvas());
	}
	std::vector<godot::Node *> met;
	const ControlMap controls(viewport);
	const auto is_found = [&] {
		return std::any_of(met.begin(), met.end(), [&](godot::Node *one) { return belongs(one, target, around); });
	};
	std::optional<godot::Vector2> first_tried;
	const auto reaches = [&](const godot::Vector2 &point) {
		first_tried = first_tried.value_or(point);
		if (stops_mouse(controls.at(point)) != nullptr) {
			return false;
		}
		met = met_in_2d(target, viewport, point);
		return is_found();
	};
	aim.point = !wanted.has_value() ? first_point(parts, view, reaches) : reaches(*wanted) ? wanted : std::nullopt;
	bool is_met = aim.point.has_value();
	if (!is_met) {
		if (!first_tried.has_value() || (!wanted.has_value() && !is_any_seen(parts))) {
			aim.problem = problem + (first_tried.has_value() ? front_text(*first_tried, stops_mouse(controls.at(*first_tried))) : std::string());
			return;
		}
		aim.point = first_tried;
		met = met_in_2d(target, viewport, *aim.point);
		// Then only controls are in the way, and the caller sees those itself.
		is_met = is_found();
	}
	if (!is_met) {
		aim.note = node_text(target) + (has_shape ? ". Nothing finds its collision shape. Look at its collision_layer" : missing_shape(is_empty));
		aim.note += met.empty() ? ". No body is at that point" : "";
	}
	std::vector<godot::Node *> others;
	godot::CollisionObject2D *own = nullptr;
	for (godot::Node *one : met) {
		if (!belongs(one, target, around)) {
			others.push_back(one);
		} else if (auto *body = godot::Object::cast_to<godot::CollisionObject2D>(one); body != nullptr && (own == nullptr || !own->is_pickable())) {
			own = body;
		}
	}
	const godot::Vector2 spot = target.get_global_transform_with_canvas().affine_inverse().xform(*aim.point);
	aim.spot = { godot::Vector3(spot.x, spot.y, 0.0F), true };
	if (is_met) {
		aim.note = name_of(own == nullptr ? &target : static_cast<godot::Node *>(own));
		if (own != nullptr && !own->is_pickable()) {
			aim.note += ". Its input_pickable is off, so its `_input_event` gets nothing";
		}
		aim.note += picking_fault(viewport);
	}
	for (std::size_t index = 0; index < std::min(others.size(), MOST_NAMED); ++index) {
		aim.note += (index == 0 ? ". At the same point: " : "; ") + name_of(others[index]);
	}
	if (others.size() > MOST_NAMED) {
		aim.note += "; and " + std::to_string(others.size() - MOST_NAMED) + " more";
	}
	if (!others.empty() && viewport.get_physics_object_picking_first_only()) {
		aim.note += ". Only one of them gets `_input_event`, because physics_object_picking_first_only is on";
	}
}

/// Whether the mouse could meet `target` at all, or the reason in `problem` why not.
bool is_shown(const godot::Node &target, const godot::Window &root, std::string &problem) {
	const auto *in_3d = godot::Object::cast_to<godot::Node3D>(&target);
	const auto *in_2d = godot::Object::cast_to<godot::Node2D>(&target);
	if (in_3d == nullptr && in_2d == nullptr) {
		problem = "it is " + node_text(target) + ", which has no place in the view";
	} else if (in_3d != nullptr ? !in_3d->is_visible_in_tree() : !in_2d->is_visible_in_tree()) {
		problem = "it is not visible";
	} else {
		return gets_mouse(*target.get_viewport(), root, problem);
	}
	return false;
}

} // namespace

WorldAim aim_at_world(godot::Node &target, const godot::Window &root, const std::optional<godot::Vector2> &wanted) {
	WorldAim aim;
	godot::Viewport *viewport = target.get_viewport();
	if (!is_shown(target, root, aim.problem)) {
		return aim;
	}
	const std::optional<godot::Vector2> shown = wanted.has_value() ? std::optional(viewport->get_screen_transform().affine_inverse().xform(*wanted)) : std::nullopt;
	if (auto *in_3d = godot::Object::cast_to<godot::Node3D>(&target)) {
		aim_in_3d(*in_3d, *viewport, shown, aim);
	} else if (auto *in_2d = godot::Object::cast_to<godot::Node2D>(&target)) {
		aim_in_2d(*in_2d, *viewport, shown, aim);
	}
	if (aim.point.has_value()) {
		aim.point = viewport->get_screen_transform().xform(*aim.point);
	}
	return aim;
}

std::optional<godot::Vector2> point_of_spot(const godot::Node &target, const WorldSpot &spot, const godot::Window &root, std::string &problem) {
	if (!is_shown(target, root, problem)) {
		return std::nullopt;
	}
	godot::Viewport *viewport = target.get_viewport();
	std::optional<godot::Vector2> point;
	if (const auto *in_2d = godot::Object::cast_to<godot::Node2D>(&target)) {
		point = in_2d->get_global_transform_with_canvas().xform(godot::Vector2(spot.place.x, spot.place.y));
	} else if (const godot::Camera3D *camera = viewport->get_camera_3d(); camera == nullptr) {
		problem = NO_CAMERA;
	} else if (const auto *in_3d = godot::Object::cast_to<godot::Node3D>(&target)) {
		point = View3D(*viewport, *camera).point_of(in_3d->get_global_transform().xform(spot.place), problem);
	}
	return point.has_value() ? viewport->get_screen_transform().xform(*point) : point;
}

} // namespace gubbins::remote
