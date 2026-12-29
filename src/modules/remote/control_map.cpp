#include "modules/remote/control_map.h"

#include <algorithm>
#include <cstdint>

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/viewport.hpp>

namespace gubbins::remote {

namespace {

bool has_point(godot::Control &control, const godot::Vector2 &point) {
	const godot::StringName own("_has_point");
	return control.get_script().get_type() != godot::Variant::NIL && control.has_method(own) ? bool(control.call(own, point)) : godot::Rect2(godot::Vector2(), control.get_size()).has_point(point);
}

} // namespace

ControlMap::ControlMap(const godot::Viewport &view) {
	collect(view, false);
	std::stable_sort(tops_.begin(), tops_.end(), [](const Top &one, const Top &other) { return one.layer < other.layer; });
}

godot::Control *ControlMap::at(const godot::Vector2 &point) const {
	for (auto top = tops_.rbegin(); top != tops_.rend(); ++top) {
		if (godot::Control *found = find(*top->control, point, top->outer)) {
			return found;
		}
	}
	return nullptr;
}

bool ControlMap::shows(godot::Control &control, const godot::Vector2 &point) {
	const auto is_in = [&point](godot::Control &one) { return has_point(one, one.get_global_transform_with_canvas().affine_inverse().xform(point)); };
	if (!is_in(control)) {
		return false;
	}
	for (auto *holder = godot::Object::cast_to<godot::CanvasItem>(&control); holder != nullptr && !holder->is_set_as_top_level();) {
		holder = godot::Object::cast_to<godot::CanvasItem>(holder->get_parent());
		auto *one = godot::Object::cast_to<godot::Control>(holder);
		if (one != nullptr && one->is_clipping_contents() && !is_in(*one)) {
			return false;
		}
	}
	return true;
}

void ControlMap::collect(const godot::Node &node, bool is_in_control) {
	for (std::int32_t index = 0; index < node.get_child_count(); ++index) {
		godot::Node *child = node.get_child(index);
		if (godot::Object::cast_to<godot::Viewport>(child) != nullptr) {
			continue;
		}
		auto *item = godot::Object::cast_to<godot::CanvasItem>(child);
		const bool is_held = is_in_control && item != nullptr && !item->is_set_as_top_level();
		auto *control = godot::Object::cast_to<godot::Control>(child);
		if (control != nullptr && !is_held && control->is_visible_in_tree()) {
			const godot::CanvasLayer *layer = control->get_canvas_layer_node();
			const auto *holder = godot::Object::cast_to<godot::CanvasItem>(control->get_parent());
			tops_.push_back({ control, layer == nullptr ? 0 : layer->get_layer(), holder != nullptr && !control->is_set_as_top_level() ? holder->get_global_transform_with_canvas() : control->get_canvas_transform() });
		}
		collect(*child, is_held || control != nullptr);
	}
}

godot::Control *ControlMap::find(godot::CanvasItem &item, const godot::Vector2 &point, const godot::Transform2D &outer) {
	if (!item.is_visible()) {
		return nullptr;
	}
	const godot::Transform2D here = outer * item.get_transform();
	if (here.determinant() == 0.0F) {
		return nullptr;
	}
	auto *control = godot::Object::cast_to<godot::Control>(&item);
	const bool is_in = control != nullptr && has_point(*control, here.affine_inverse().xform(point));
	if (control == nullptr || is_in || !control->is_clipping_contents()) {
		for (std::int32_t index = item.get_child_count() - 1; index >= 0; --index) {
			auto *child = godot::Object::cast_to<godot::CanvasItem>(item.get_child(index));
			godot::Control *found = child == nullptr || child->is_set_as_top_level() ? nullptr : find(*child, point, here);
			if (found != nullptr) {
				return found;
			}
		}
	}
	return is_in && control->get_mouse_filter_with_override() != godot::Control::MOUSE_FILTER_IGNORE ? control : nullptr;
}

} // namespace gubbins::remote
