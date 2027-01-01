#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/draw/canvas_item.h"

namespace gubbins {

/// The small bars of a board, all in one canvas item: the fill of each budget, its track, and the swatches of a legend.
/// It records them again only in a frame where one changed by a pixel or a colour, one command a bar: each is a patch of a
/// small picture of a rounded square, made once a radius, so bars of one radius batch.
class BarLayer {
public:
	/// Makes its item under `parent`, at `draw_index` among its siblings.
	void create(const godot::RID &parent, std::int32_t draw_index);
	bool exists() const { return item_.exists(); }

	/// Forgets every bar: before the rows that own them are built again.
	void clear();
	/// A new bar, over those before it, that shows nothing until `set`.
	std::size_t add();
	/// Shows the bar at `rect`, snapped to whole pixels, in `colour`. A bar with no width or height draws nothing.
	void set(std::size_t bar, const godot::Rect2 &rect, const godot::Color &colour);
	/// Draws the bars where one changed since the last flush.
	void flush();

private:
	struct Bar {
		godot::Rect2 rect;
		godot::Color colour;
	};

	/// The picture of a square with corners of `radius` pixels.
	struct Shape {
		std::int32_t radius = 0;
		godot::Ref<godot::Texture2D> picture;
	};
	const Shape &shape_of(std::int32_t radius);

	draw::CanvasItem item_;
	std::vector<Shape> shapes_;
	std::vector<Bar> bars_;
	bool dirty_ = false;
};

} // namespace gubbins
