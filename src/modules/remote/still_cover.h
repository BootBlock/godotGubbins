#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "modules/remote/top_canvas.h"

namespace godot {
class Window;
} // namespace godot

namespace gubbins::remote {

/// A still picture of each window that the system shows, over all that the game draws in it, with a line that tells how
/// long it stays. So a person sees no flicker while the game changes its look in turns. The game draws behind it as
/// before, and the cover is the same in each turn. It is made of the renderer's own items: the game gets no node and no
/// input is taken. A window that opens after `show` has none.
class StillCover {
public:
	StillCover() = default;
	~StillCover() { hide(); }
	StillCover(const StillCover &) = delete;
	StillCover &operator=(const StillCover &) = delete;

	/// Takes the pictures, for which the graphics card stops the game once.
	void show(std::optional<std::int64_t> left_s);
	/// Writes the seconds that are left, where they are others.
	void tell(std::optional<std::int64_t> left_s);
	void hide();

private:
	struct Sheet {
		// Before its items, which are freed first.
		TopCanvas canvas;
		draw::CanvasItem picture;
		draw::CanvasItem line;
		godot::Ref<godot::ImageTexture> texture;
		godot::Vector2 size;
	};

	void add(godot::Window &window);
	void write(const Sheet &sheet) const;

	std::vector<Sheet> sheets_;
	godot::Ref<godot::Font> font_;
	std::optional<std::int64_t> left_s_;
};

} // namespace gubbins::remote
