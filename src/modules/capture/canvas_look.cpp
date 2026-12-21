#include "modules/capture/canvas_look.h"

#include <algorithm>
#include <iterator>

#include <godot_cpp/classes/animated_sprite2d.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/curve.hpp>
#include <godot_cpp/classes/gpu_particles2d.hpp>
#include <godot_cpp/classes/line2d.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/mesh_instance2d.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/multi_mesh_instance2d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/parallax2d.hpp>
#include <godot_cpp/classes/parallax_layer.hpp>
#include <godot_cpp/classes/polygon2d.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/sprite2d.hpp>
#include <godot_cpp/classes/sprite_frames.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "modules/capture/name_key.h"

namespace gubbins::capture {

namespace {

/// The engine class of `object`, an extension's own included.
godot::StringName class_of(const godot::Object &object) {
	godot::StringName name;
	godot::gdextension_interface::object_get_class_name(object._owner, godot::gdextension_interface::library,
			reinterpret_cast<GDExtensionStringNamePtr>(name._native_ptr()));
	return name;
}

/// Whether any of `local`, in `item`'s own space, is in the visible rectangle of its viewport.
bool in_view(const godot::CanvasItem &item, const godot::Rect2 &local) {
	return item.get_viewport_rect().intersects(item.get_global_transform_with_canvas().xform(local), true);
}

/// Whether `control` is drawn at a place of its own, which its transform leaves out.
bool moved_for_looks(const godot::Control &control) {
	return control.is_offset_transform_enabled() && control.is_offset_transform_visual_only();
}

godot::Rect2 flat(const godot::AABB &box) {
	return godot::Rect2(box.position.x, box.position.y, box.size.x, box.size.y);
}

/// The bounds of `points` moved by `offset`; none are the origin alone, and more than `most` are not told.
std::optional<godot::Rect2> bounds_of_points(
		const godot::PackedVector2Array &points, const godot::Vector2 &offset, std::int64_t most) {
	const std::int64_t count = points.size();
	if (count == 0) {
		return godot::Rect2();
	}
	if (count > most) {
		return std::nullopt;
	}
	godot::Rect2 bounds = godot::Rect2::from_points(points.ptr(), static_cast<int>(count));
	bounds.position += offset;
	return bounds;
}

} // namespace

const CanvasLook::Entry CanvasLook::CLASSES[] = {
	{ "Sprite2D", Kind::SPRITE },
	{ "AnimatedSprite2D", Kind::ANIMATED_SPRITE },
	{ "Polygon2D", Kind::POLYGON },
	{ "Line2D", Kind::LINE },
	{ "MeshInstance2D", Kind::MESH },
	{ "MultiMeshInstance2D", Kind::MULTIMESH },
	{ "GPUParticles2D", Kind::PARTICLES },
	{ "Parallax2D", Kind::PARALLAX_2D },
	{ "ParallaxLayer", Kind::PARALLAX_LAYER },
	{ "Node2D", Kind::NOTHING },
	{ "CharacterBody2D", Kind::NOTHING },
	{ "RigidBody2D", Kind::NOTHING },
	{ "StaticBody2D", Kind::NOTHING },
	{ "AnimatableBody2D", Kind::NOTHING },
	{ "PhysicalBone2D", Kind::NOTHING },
	{ "Area2D", Kind::NOTHING },
	{ "CollisionShape2D", Kind::NOTHING },
	{ "CollisionPolygon2D", Kind::NOTHING },
	{ "RayCast2D", Kind::NOTHING },
	{ "ShapeCast2D", Kind::NOTHING },
	{ "Marker2D", Kind::NOTHING },
	{ "Camera2D", Kind::NOTHING },
	{ "Path2D", Kind::NOTHING },
	{ "PathFollow2D", Kind::NOTHING },
	{ "RemoteTransform2D", Kind::NOTHING },
	{ "AudioStreamPlayer2D", Kind::NOTHING },
	{ "AudioListener2D", Kind::NOTHING },
	{ "Skeleton2D", Kind::NOTHING },
	{ "Bone2D", Kind::NOTHING },
	{ "PinJoint2D", Kind::NOTHING },
	{ "GrooveJoint2D", Kind::NOTHING },
	{ "DampedSpringJoint2D", Kind::NOTHING },
	{ "NavigationRegion2D", Kind::NOTHING },
	{ "NavigationLink2D", Kind::NOTHING },
	{ "NavigationObstacle2D", Kind::NOTHING },
	{ "VisibleOnScreenNotifier2D", Kind::NOTHING },
	{ "VisibleOnScreenEnabler2D", Kind::NOTHING },
};

CanvasLook::CanvasLook() : draw_method_("_draw"), draw_signal_("draw") {
	kinds_.reserve(std::size(CLASSES));
	for (const Entry &entry : CLASSES) {
		kinds_.push_back(Named{ godot::StringName(entry.name), entry.kind });
	}
}

Look CanvasLook::at(godot::CanvasItem &item) const {
	if (godot::Control *control = godot::Object::cast_to<godot::Control>(&item)) {
		return at_control(*control);
	}
	const Kind kind = kind_of(item);
	const bool draws_itself = kind != Kind::NOTHING && kind != Kind::PARALLAX_2D && kind != Kind::PARALLAX_LAYER;
	if (!item.is_visible_in_tree()) {
		return draws_itself ? Look::OUT_OF_VIEW : Look::NOTHING;
	}
	if (!draws_itself) {
		return repeats(item, kind) || draws_by_hand(item) ? Look::UNTOLD : Look::NOTHING;
	}
	const std::optional<godot::Rect2> bounds = bounds_of(item, kind);
	if (!bounds.has_value()) {
		return Look::UNTOLD;
	}
	if (in_view(item, *bounds)) {
		return Look::SEEN;
	}
	return draws_by_hand(item) ? Look::UNTOLD : Look::OUT_OF_VIEW;
}

Look CanvasLook::at_control(godot::Control &control) const {
	if (!control.is_visible_in_tree()) {
		return Look::OUT_OF_VIEW;
	}
	if (in_view(control, godot::Rect2(godot::Vector2(), control.get_size()))) {
		return Look::SEEN;
	}
	if (moved_for_looks(control)) {
		return Look::UNTOLD;
	}
	if (control.is_clipping_contents()) {
		return Look::OUT_OF_VIEW; // Nothing it draws, by hand or not, passes its rectangle.
	}
	const bool of_engine = godot::ClassDBSingleton::get_singleton()->class_get_api_type(class_of(control)) ==
			godot::ClassDBSingleton::API_CORE;
	return !of_engine || draws_by_hand(control) ? Look::UNTOLD : Look::OUT_OF_VIEW;
}

bool CanvasLook::drawn_elsewhere(const godot::Node &node) const {
	godot::Node *around = node.get_parent();
	for (std::size_t level = 0; around != nullptr && level < MAX_AROUND; ++level) {
		if (godot::Object::cast_to<godot::Viewport>(around) != nullptr) {
			return false;
		}
		if (const godot::Control *control = godot::Object::cast_to<godot::Control>(around)) {
			if (moved_for_looks(*control)) {
				return true;
			}
		} else if (const godot::CanvasItem *item = godot::Object::cast_to<godot::CanvasItem>(around)) {
			if (repeats(*item, kind_of(*item))) {
				return true;
			}
		}
		around = around->get_parent();
	}
	return around != nullptr;
}

CanvasLook::Kind CanvasLook::kind_of(const godot::CanvasItem &item) const {
	const godot::StringName name = class_of(item);
	const void *key = key_of(name);
	const auto found = std::find_if(
			kinds_.begin(), kinds_.end(), [key](const Named &named) { return key_of(named.name) == key; });
	return found != kinds_.end() ? found->kind : Kind::UNTOLD;
}

bool CanvasLook::draws_by_hand(const godot::CanvasItem &item) const {
	return item.has_method(draw_method_) || item.has_connections(draw_signal_);
}

bool CanvasLook::repeats(const godot::CanvasItem &item, Kind kind) {
	// `kind` names the item's class exactly, so each cast is to the class it is.
	if (kind == Kind::PARALLAX_2D) {
		return static_cast<const godot::Parallax2D &>(item).get_repeat_size() != godot::Vector2();
	}
	if (kind == Kind::PARALLAX_LAYER) {
		return static_cast<const godot::ParallaxLayer &>(item).get_mirroring() != godot::Vector2();
	}
	return false;
}

std::optional<godot::Rect2> CanvasLook::bounds_of(const godot::CanvasItem &item, Kind kind) {
	// `kind` names the item's class exactly, so each cast is to the class it is. An item with nothing set to draw yet is
	// told by its origin alone, an empty rectangle.
	switch (kind) {
		case Kind::SPRITE:
			return static_cast<const godot::Sprite2D &>(item).get_rect();
		case Kind::ANIMATED_SPRITE: {
			const auto &sprite = static_cast<const godot::AnimatedSprite2D &>(item);
			const godot::Ref<godot::SpriteFrames> frames = sprite.get_sprite_frames();
			const godot::StringName animation = sprite.get_animation();
			if (frames.is_null() || !frames->has_animation(animation)) {
				return godot::Rect2();
			}
			const godot::Ref<godot::Texture2D> texture = frames->get_frame_texture(animation, sprite.get_frame());
			if (texture.is_null()) {
				return godot::Rect2();
			}
			const godot::Vector2 size = texture->get_size();
			const godot::Vector2 corner = sprite.is_centered() ? size * -0.5F : godot::Vector2();
			return godot::Rect2(corner + sprite.get_offset(), size);
		}
		case Kind::POLYGON: {
			const auto &polygon = static_cast<const godot::Polygon2D &>(item);
			if (polygon.get_invert_enabled() || !polygon.get_skeleton().is_empty()) {
				return std::nullopt; // It draws around its points, or where its bones are.
			}
			return bounds_of_points(polygon.get_polygon(), polygon.get_offset(), MAX_POINTS);
		}
		case Kind::LINE: {
			const auto &line = static_cast<const godot::Line2D &>(item);
			if (line.get_curve().is_valid()) {
				return std::nullopt; // Its width is the curve's to say.
			}
			std::optional<godot::Rect2> bounds = bounds_of_points(line.get_points(), godot::Vector2(), MAX_POINTS);
			if (bounds.has_value()) {
				// A sharp joint reaches out by up to its limit times half the width.
				bounds->grow_by(line.get_width() * std::max(1.0F, line.get_sharp_limit()));
			}
			return bounds;
		}
		case Kind::MESH: {
			const godot::Ref<godot::Mesh> mesh = static_cast<const godot::MeshInstance2D &>(item).get_mesh();
			return mesh.is_valid() ? flat(mesh->get_aabb()) : godot::Rect2();
		}
		case Kind::MULTIMESH: {
			const godot::Ref<godot::MultiMesh> multimesh =
					static_cast<const godot::MultiMeshInstance2D &>(item).get_multimesh();
			return multimesh.is_valid() ? flat(multimesh->get_aabb()) : godot::Rect2();
		}
		case Kind::PARTICLES:
			return static_cast<const godot::GPUParticles2D &>(item).get_visibility_rect();
		case Kind::NOTHING:
		case Kind::PARALLAX_2D:
		case Kind::PARALLAX_LAYER:
		case Kind::UNTOLD:
			break;
	}
	return std::nullopt;
}

} // namespace gubbins::capture
