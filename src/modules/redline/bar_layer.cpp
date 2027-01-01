#include "modules/redline/bar_layer.h"

#include <algorithm>

#include <godot_cpp/classes/rendering_server.hpp>

namespace gubbins {

namespace {

/// The roundness of a bar's corners, as a share of its height.
constexpr float ROUNDNESS = 0.35f;

} // namespace

void BarLayer::create(const godot::RID &parent, std::int32_t draw_index) {
	item_.create(parent);
	godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(item_.rid(), draw_index);
	box_.instantiate();
	box_->set_anti_aliased(true);
}

void BarLayer::clear() {
	bars_.clear();
	dirty_ = true;
}

std::size_t BarLayer::add() {
	bars_.emplace_back();
	return bars_.size() - 1;
}

void BarLayer::set(std::size_t bar, const godot::Rect2 &rect, const godot::Color &colour) {
	const godot::Vector2 from = rect.position.round();
	const godot::Rect2 snapped(from, rect.get_end().round() - from);
	Bar &shown = bars_[bar];
	if (shown.rect == snapped && shown.colour == colour) {
		return;
	}
	shown = { snapped, colour };
	dirty_ = true;
}

void BarLayer::flush() {
	if (!dirty_ || !item_.exists()) {
		return;
	}
	dirty_ = false;
	godot::RenderingServer::get_singleton()->canvas_item_clear(item_.rid());
	for (const Bar &bar : bars_) {
		if (bar.rect.size.x < 1.0f || bar.rect.size.y < 1.0f) {
			continue;
		}
		const float radius = std::max(1.0f, std::min(bar.rect.size.x, bar.rect.size.y) * ROUNDNESS);
		box_->set_corner_radius_all(static_cast<std::int32_t>(radius));
		box_->set_bg_color(bar.colour);
		box_->draw(item_.rid(), bar.rect);
	}
}

} // namespace gubbins
