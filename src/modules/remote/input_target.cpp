#include "modules/remote/input_target.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

#include <godot_cpp/classes/base_button.hpp>
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/sub_viewport_container.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/control_map.h"
#include "modules/remote/node_access.h"
#include "modules/remote/value_text.h"

namespace gubbins::remote {

namespace {

/// The parts of a control's width and height where a look for others over it goes.
constexpr std::array<float, 3> LOOKED_AT{ 0.1F, 0.5F, 0.9F };

} // namespace

std::string point_text(const godot::Vector2 &point, const char *between) {
	return std::to_string(static_cast<std::int64_t>(point.x)) + between + std::to_string(static_cast<std::int64_t>(point.y));
}

std::string node_text(const godot::Node &node) {
	std::string text = utf8_of(node.get_class());
	if (const auto *button = godot::Object::cast_to<godot::Button>(&node); button != nullptr && !button->get_text().is_empty()) {
		text += " " + value_text(button->get_text());
	}
	text += ", " + path_text(node);
	const auto *button = godot::Object::cast_to<godot::BaseButton>(&node);
	if (button != nullptr && button->is_disabled()) {
		text += ". It is disabled";
	}
	if (!node.can_process()) {
		text += ". It does not run now, because of a pause or its process mode, so it does not react";
	}
	return text;
}

godot::Window *main_window() {
	const godot::SceneTree *tree = running_tree();
	return tree == nullptr ? nullptr : tree->get_root();
}

godot::Control *control_with_focus(godot::Window &root) {
	godot::Window *window = &root;
	for (bool has_inner = true; has_inner;) {
		has_inner = false;
		const godot::TypedArray<godot::Window> inside = window->get_embedded_subwindows();
		for (std::int64_t index = 0; index < inside.size() && !has_inner; ++index) {
			if (auto *one = godot::Object::cast_to<godot::Window>(inside[index]); one != nullptr && one->is_visible() && one->has_focus()) {
				window = one;
				has_inner = true;
			}
		}
	}
	if (godot::Control *control = window->gui_get_focus_owner()) {
		return control;
	}
	// The window does not know the focus inside a SubViewport.
	const godot::TypedArray<godot::Node> views = window->find_children("*", "SubViewport", true, false);
	for (std::int64_t index = 0; index < views.size(); ++index) {
		const auto *view = godot::Object::cast_to<godot::SubViewport>(views[index]);
		if (view != nullptr && godot::Object::cast_to<godot::SubViewportContainer>(view->get_parent()) != nullptr && view->gui_get_focus_owner() != nullptr) {
			return view->gui_get_focus_owner();
		}
	}
	return nullptr;
}

std::string UnderMouse::text() const {
	return control != nullptr ? node_text(*control) : window != nullptr ? "the window " + value_text(window->get_title()) + ", " + path_text(*window) : std::string();
}

namespace {

/// The last window at `point` that `root` or a window in it draws inside, or null.
const godot::Window *window_at(const godot::Window &root, godot::Vector2 point) {
	const godot::Window *window = &root;
	for (bool has_inner = true; has_inner;) {
		has_inner = false;
		const godot::TypedArray<godot::Window> inside = window->get_embedded_subwindows();
		// The last one is in front.
		for (std::int64_t index = inside.size() - 1; index >= 0 && !has_inner; --index) {
			const auto *one = godot::Object::cast_to<godot::Window>(inside[index]);
			if (one != nullptr && one->is_visible() && !one->get_flag(godot::Window::FLAG_MOUSE_PASSTHROUGH) &&
					godot::Rect2(one->get_position_with_decorations(), one->get_size_with_decorations()).has_point(point)) {
				point = one->get_final_transform().affine_inverse().xform(point - godot::Vector2(one->get_position()));
				window = one;
				has_inner = true;
			}
		}
	}
	return window == &root ? nullptr : window;
}

/// What is at `point`, where `control_in` gives the control that a view has there.
template <typename ControlIn>
UnderMouse what_is_at(const godot::Window &root, const godot::Vector2 &point, ControlIn control_in) {
	UnderMouse under;
	under.window = window_at(root, point);
	under.control = control_in(under.window == nullptr ? root : *under.window);
	while (const auto *container = godot::Object::cast_to<godot::SubViewportContainer>(under.control)) {
		const godot::Control *inner = nullptr;
		for (std::int32_t index = 0; index < container->get_child_count() && inner == nullptr; ++index) {
			const auto *view = godot::Object::cast_to<godot::SubViewport>(container->get_child(index));
			inner = view == nullptr ? nullptr : control_in(*view);
		}
		if (inner == nullptr) {
			break;
		}
		under.control = inner;
	}
	return under;
}

} // namespace

UnderMouse under_mouse(const godot::Window &root, const godot::Vector2 &point) {
	return what_is_at(root, point, [](const godot::Viewport &view) { return view.gui_get_hovered_control(); });
}

UnderMouse under_finger(const godot::Window &root, const godot::Vector2 &point) {
	const godot::Vector2 in_window = root.get_screen_transform().xform(point);
	return what_is_at(root, point, [&](const godot::Viewport &view) { return ControlMap(view).at(view.get_screen_transform().affine_inverse().xform(in_window)); });
}

const godot::Control *part_under(const godot::Node &target, const godot::Window &root, const godot::Vector2 &point, const UnderMouse &under, bool is_looked_up) {
	const auto part = [&target](const godot::Control *control) {
		return control != nullptr && (control == &target || target.is_ancestor_of(const_cast<godot::Control *>(control))) ? control : nullptr;
	};
	const godot::Viewport *view = target.get_viewport();
	// A window or a SubViewport that holds the target may hold others in front of it, so its own view answers.
	if (!is_looked_up) {
		return part(view->gui_get_hovered_control());
	}
	// Each SubViewport of a container gets the finger, and `under` names a control of the first.
	const bool is_beside = under.control != nullptr && under.control->get_viewport() != view && under.control->get_viewport()->get_parent() == view->get_parent() &&
			godot::Object::cast_to<godot::SubViewportContainer>(view->get_parent()) != nullptr;
	return part(is_beside ? ControlMap(*view).at(view->get_screen_transform().affine_inverse().xform(root.get_screen_transform().xform(point))) : under.control);
}

std::string covered_text(godot::Control &target, const godot::Window &root) {
	const godot::Viewport *view = target.get_viewport();
	const godot::Transform2D place = target.get_global_transform_with_canvas();
	std::unordered_map<const godot::Viewport *, ControlMap> maps;
	std::string other;
	int covered = 0;
	for (const float across : LOOKED_AT) {
		for (const float down : LOOKED_AT) {
			const godot::Vector2 point = place.xform(target.get_size() * godot::Vector2(across, down));
			if (!ControlMap::shows(target, point)) {
				continue;
			}
			const godot::Vector2 in_window = view->get_screen_transform().xform(point);
			const UnderMouse under = what_is_at(root, root.get_screen_transform().affine_inverse().xform(in_window), [&](const godot::Viewport &one) {
				return maps.try_emplace(&one, one).first->second.at(one.get_screen_transform().affine_inverse().xform(in_window));
			});
			// One that holds it is there where it lets the mouse through. Two views of one container both get the mouse.
			auto *control = const_cast<godot::Control *>(under.control);
			const bool is_own = control == nullptr ? under.window == nullptr || under.window == view
												   : control == &target || target.is_ancestor_of(control) || control->is_ancestor_of(&target) ||
							(control->get_viewport() != view && control->get_viewport()->get_parent() == view->get_parent());
			if (!is_own) {
				other = !other.empty() ? other : control == nullptr ? under.text() : utf8_of(control->get_class()) + ", " + path_text(*control);
				++covered;
			}
		}
	}
	return other.empty() ? other : ". But " + other + ", lies over a part of it, at " + std::to_string(covered) + " of " + std::to_string(LOOKED_AT.size() * LOOKED_AT.size()) + " points";
}

const godot::Window *exclusive_window(const godot::Window &root) {
	const godot::TypedArray<godot::Node> windows = root.find_children("*", "Window", true, false);
	for (std::int64_t index = 0; index < windows.size(); ++index) {
		const auto *one = godot::Object::cast_to<godot::Window>(windows[index]);
		if (one != nullptr && one->is_visible() && one->is_exclusive() && !one->is_embedded() && one->get_parent()->get_window() == &root) {
			return one;
		}
	}
	return nullptr;
}

const godot::Control *stops_mouse(const godot::Control *control) {
	while (control != nullptr && control->get_mouse_filter_with_override() != godot::Control::MOUSE_FILTER_STOP) {
		control = control->is_set_as_top_level() ? nullptr : control->get_parent_control();
	}
	return control;
}

bool gets_mouse(const godot::Viewport &view, const godot::Window &root, std::string &problem) {
	for (const godot::Viewport *outer = &view; outer != &root;) {
		if (outer->is_input_disabled()) {
			problem = "gui_disable_input is on in its view, " + path_text(*outer);
			return false;
		}
		if (const auto *window = godot::Object::cast_to<godot::Window>(outer)) {
			if (!window->is_embedded()) {
				problem = "it is in a window of its own. Only the main window gets input";
				return false;
			}
		} else if (const auto *container = godot::Object::cast_to<godot::SubViewportContainer>(outer->get_parent()); container == nullptr) {
			problem = "it is in a SubViewport without a SubViewportContainer, which gets no mouse";
			return false;
		} else if (container->get_mouse_filter_with_override() == godot::Control::MOUSE_FILTER_IGNORE) {
			problem = "the mouse filter of its SubViewportContainer is Ignore, so its view gets no mouse";
			return false;
		}
		outer = outer->get_parent()->get_viewport();
	}
	return true;
}

std::optional<godot::Vector2> middle_of(const godot::Control &control, const godot::Window &root, std::string &problem) {
	if (!control.is_visible_in_tree()) {
		problem = "it is not visible";
		return std::nullopt;
	}
	const godot::Viewport *view = control.get_viewport();
	if (!gets_mouse(*view, root, problem)) {
		return std::nullopt;
	}
	return (view->get_screen_transform() * control.get_global_transform_with_canvas()).xform(control.get_size() / 2.0F);
}

} // namespace gubbins::remote
