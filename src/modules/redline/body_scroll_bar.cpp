#include "modules/redline/body_scroll_bar.h"

#include <algorithm>

#include <godot_cpp/classes/rendering_server.hpp>

namespace gubbins {

namespace {

/// The least height of the thumb, as a multiple of its width, so a long page keeps one that a pointer can take.
constexpr float LEAST_THUMB = 6.0f;

} // namespace

void BodyScrollBar::place(const godot::Rect2 &track, const Extent &extent, const godot::Color &colour) {
	track_ = track;
	extent_ = extent;
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(item_.rid());
	if (!overflows()) {
		is_held_ = false;
		thumb_ = godot::Rect2();
		return;
	}
	const float height = std::min(track.size.y, std::max(track.size.x * LEAST_THUMB, track.size.y * extent.body / extent.content));
	const float way = extent.scroll / (extent.content - extent.body);
	thumb_ = godot::Rect2(track.position + godot::Vector2(0.0f, (track.size.y - height) * way), godot::Vector2(track.size.x, height));
	server->canvas_item_add_rect(item_.rid(), thumb_, colour);
}

std::optional<float> BodyScrollBar::grab(const godot::Vector2 &position, float reach) {
	if (!overflows() || !track_.grow(reach).has_point(position)) {
		return std::nullopt;
	}
	// A press beside the thumb brings its middle there.
	const float in_thumb = position.y - thumb_.position.y;
	held_at_ = in_thumb >= 0.0f && in_thumb < thumb_.size.y ? in_thumb : thumb_.size.y * 0.5f;
	is_held_ = true;
	return drag(position);
}

float BodyScrollBar::drag(const godot::Vector2 &position) const {
	const float room = track_.size.y - thumb_.size.y;
	const float way = room > 0.0f ? (position.y - held_at_ - track_.position.y) / room : 0.0f;
	return std::clamp(way, 0.0f, 1.0f) * std::max(0.0f, extent_.content - extent_.body);
}

} // namespace gubbins
