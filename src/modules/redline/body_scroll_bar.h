#pragma once

#include <optional>

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"

namespace gubbins {

/// The scroll bar beside the body of a panel: the sign that there are more rows than the panel shows. It is drawn only
/// while the content is taller than the body, and it is recorded again only when the panel lays out.
class BodyScrollBar {
public:
	/// What of the content is in sight, in pixels.
	struct Extent {
		float content = 0.0f;
		float body = 0.0f;
		float scroll = 0.0f;
	};

	void create(const godot::RID &parent) { item_.create(parent); }
	/// Draws the thumb for `extent` in `track`, or nothing where the whole content is in sight.
	void place(const godot::Rect2 &track, const Extent &extent, const godot::Color &colour);

	/// Takes hold of the bar at `position`, within `reach` pixels beside it. The scroll to show now, or none where the bar
	/// is not under it.
	std::optional<float> grab(const godot::Vector2 &position, float reach);
	/// The scroll for the pointer at `position` while the bar is held.
	float drag(const godot::Vector2 &position) const;
	bool is_held() const { return is_held_; }
	void release() { is_held_ = false; }

private:
	bool overflows() const { return extent_.content > extent_.body && extent_.body > 0.0f; }

	draw::CanvasItem item_;
	godot::Rect2 track_;
	godot::Rect2 thumb_;
	Extent extent_;
	/// Where in the thumb the pointer holds it, from its top.
	float held_at_ = 0.0f;
	bool is_held_ = false;
};

} // namespace gubbins
