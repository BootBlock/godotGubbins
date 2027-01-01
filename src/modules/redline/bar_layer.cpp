#include "modules/redline/bar_layer.h"

#include <algorithm>
#include <cmath>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/rendering_server.hpp>

namespace gubbins {

namespace {

/// The roundness of a bar's corners, as a share of its height.
constexpr float ROUNDNESS = 0.35f;
/// The least width and height of a bar that has round corners.
constexpr float LEAST_ROUND = 2.0f;

/// A white square with corners of `radius` pixels and a middle of two, each pixel as opaque as the shape covers it.
godot::Ref<godot::Texture2D> rounded_square(std::int32_t radius) {
	const std::int32_t side = radius * 2 + 2;
	const godot::Ref<godot::Image> image = godot::Image::create_empty(side, side, false, godot::Image::FORMAT_RGBA8);
	const auto round = static_cast<float>(radius);
	// How far the middle of a pixel is into a corner, along one axis.
	const auto into_corner = [side, round](std::int32_t at) {
		return std::max(0.0f, round - static_cast<float>(std::min(at, side - 1 - at)) - 0.5f);
	};
	for (std::int32_t y = 0; y < side; ++y) {
		for (std::int32_t x = 0; x < side; ++x) {
			const float covered = std::clamp(round - std::hypot(into_corner(x), into_corner(y)) + 0.5f, 0.0f, 1.0f);
			image->set_pixel(x, y, godot::Color(1.0f, 1.0f, 1.0f, covered));
		}
	}
	return godot::ImageTexture::create_from_image(image);
}

} // namespace

void BarLayer::create(const godot::RID &parent, std::int32_t draw_index) {
	item_.create(parent);
	godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(item_.rid(), draw_index);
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

const BarLayer::Shape &BarLayer::shape_of(std::int32_t radius) {
	const auto held = std::find_if(shapes_.begin(), shapes_.end(), [radius](const Shape &shape) { return shape.radius == radius; });
	return held != shapes_.end() ? *held : shapes_.emplace_back(Shape{ radius, rounded_square(radius) });
}

void BarLayer::flush() {
	if (!dirty_ || !item_.exists()) {
		return;
	}
	dirty_ = false;
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(item_.rid());
	for (const Bar &bar : bars_) {
		if (bar.rect.size.x < 1.0f || bar.rect.size.y < 1.0f) {
			continue;
		}
		const float least = std::min(bar.rect.size.x, bar.rect.size.y);
		if (least < LEAST_ROUND) {
			server->canvas_item_add_rect(item_.rid(), bar.rect, bar.colour);
			continue;
		}
		const Shape &shape = shape_of(std::max(1, static_cast<std::int32_t>(least * ROUNDNESS)));
		const auto corner = static_cast<float>(shape.radius);
		const float side = corner * 2.0f + 2.0f;
		server->canvas_item_add_nine_patch(item_.rid(), bar.rect, godot::Rect2(0.0f, 0.0f, side, side), shape.picture->get_rid(),
				godot::Vector2(corner, corner), godot::Vector2(corner, corner), godot::RenderingServer::NINE_PATCH_STRETCH,
				godot::RenderingServer::NINE_PATCH_STRETCH, true, bar.colour);
	}
}

} // namespace gubbins
