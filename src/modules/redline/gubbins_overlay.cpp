#include "modules/redline/gubbins_overlay.h"

#include <algorithm>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/rect2i.hpp>

namespace gubbins {

namespace {

/// The space between the labels and the values, in the board's units before its scale.
constexpr float COLUMN_GAP = 16.0f;
/// The least width of its rows, in which the summary of the frame names each part.
constexpr float LEAST_WIDTH = 248.0f;

} // namespace

void GubbinsOverlay::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_corner", "corner"), &GubbinsOverlay::set_corner);
	ClassDB::bind_method(D_METHOD("get_corner"), &GubbinsOverlay::get_corner);
	ClassDB::bind_method(D_METHOD("set_margin", "margin"), &GubbinsOverlay::set_margin);
	ClassDB::bind_method(D_METHOD("get_margin"), &GubbinsOverlay::get_margin);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "corner", godot::PROPERTY_HINT_ENUM,
						 "Top left,Top right,Bottom left,Bottom right"),
			"set_corner", "get_corner");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "margin", godot::PROPERTY_HINT_RANGE, "0,128,1"), "set_margin",
			"get_margin");

	BIND_ENUM_CONSTANT(CORNER_TOP_LEFT);
	BIND_ENUM_CONSTANT(CORNER_TOP_RIGHT);
	BIND_ENUM_CONSTANT(CORNER_BOTTOM_LEFT);
	BIND_ENUM_CONSTANT(CORNER_BOTTOM_RIGHT);
}

GubbinsOverlay::GubbinsOverlay() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
}

void GubbinsOverlay::set_corner(Corner corner) {
	corner_ = corner;
	if (is_active()) {
		lay_out();
	}
}

void GubbinsOverlay::set_margin(float margin) {
	margin_ = std::max(0.0f, margin);
	if (is_active()) {
		lay_out();
	}
}

float GubbinsOverlay::open_from() const {
	return corner_ == CORNER_TOP_LEFT || corner_ == CORNER_BOTTOM_LEFT ? -1.0f : 1.0f;
}

void GubbinsOverlay::on_pins_changed() {
	set_items(get_pins()->get_ids());
}

void GubbinsOverlay::on_viewport_resized() {
	lay_out();
}

void GubbinsOverlay::on_activating() {
	const godot::PackedStringArray pinned = get_pins()->get_ids();
	if (items() != pinned) {
		set_items(pinned);
	}
}

void GubbinsOverlay::on_active_changed(bool active) {
	const godot::Callable resized = callable_mp(this, &GubbinsOverlay::on_viewport_resized);
	godot::Viewport *viewport = get_viewport();
	if (viewport == nullptr) {
		return;
	}
	if (active) {
		viewport->connect("size_changed", resized);
	} else if (viewport->is_connected("size_changed", resized)) {
		viewport->disconnect("size_changed", resized);
	}
}

godot::Rect2 GubbinsOverlay::safe_area() const {
	godot::Viewport *viewport = get_viewport();
	const godot::Rect2 visible = viewport != nullptr ? viewport->get_visible_rect() : godot::Rect2();
	godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	const godot::Vector2i window_position = display->window_get_position();
	const godot::Vector2i window_size = display->window_get_size();
	if (window_size.x <= 0 || window_size.y <= 0) {
		return visible;
	}
	const godot::Rect2i safe = display->get_display_safe_area().intersection(godot::Rect2i(window_position, window_size));
	if (safe.size.x <= 0 || safe.size.y <= 0) {
		return visible;
	}
	const godot::Vector2 to_viewport = visible.size / godot::Vector2(window_size);
	return godot::Rect2(visible.position + godot::Vector2(safe.position - window_position) * to_viewport,
			godot::Vector2(safe.size) * to_viewport);
}

void GubbinsOverlay::place_rows() {
	const float padding = this->padding();
	const float width = std::max({ scaled(LEAST_WIDTH), std::ceil(widest_label() + scaled(COLUMN_GAP) + column_width()), std::ceil(widest_head()) });
	float y = padding;
	bool first = true;
	for (Row &row : rows()) {
		y += space_above(row, first);
		first = false;
		const float height = row_height(row);
		row.rect = godot::Rect2(padding, y, width, height);
		place_row(row, true);
		y += height;
	}
	const godot::Vector2 size(width + padding * 2.0f, rows().empty() ? 0.0f : y + padding);
	draw_background(size, !rows().empty());
	const godot::Rect2 area = safe_area().grow(-scaled(margin_));
	const bool right = corner_ == CORNER_TOP_RIGHT || corner_ == CORNER_BOTTOM_RIGHT;
	const bool bottom = corner_ == CORNER_BOTTOM_LEFT || corner_ == CORNER_BOTTOM_RIGHT;
	const godot::Vector2 at(right ? area.get_end().x - size.x : area.position.x,
			bottom ? area.get_end().y - size.y : area.position.y);
	set_position(at);
	resize_to(size);
}

} // namespace gubbins
