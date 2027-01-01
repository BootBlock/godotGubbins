#pragma once

#include <utility>

#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace godot {
class Window;
} // namespace godot

namespace gubbins::remote {

/// A canvas over all that the game draws in one of its windows, in the units of the game's own controls. It is the
/// renderer's own, so the game gets no node and no input is taken. It is freed with its owner.
class TopCanvas {
public:
	explicit TopCanvas(godot::Window &window);
	~TopCanvas();
	TopCanvas(const TopCanvas &) = delete;
	TopCanvas &operator=(const TopCanvas &) = delete;
	TopCanvas(TopCanvas &&other) noexcept :
			window_(other.window_), viewport_(other.viewport_), canvas_(std::exchange(other.canvas_, godot::RID())) {}
	TopCanvas &operator=(TopCanvas &&) = delete;

	const godot::RID &rid() const { return canvas_; }
	/// The window, or null where the game closed it.
	godot::Window *window() const;

private:
	godot::ObjectID window_;
	godot::RID viewport_;
	godot::RID canvas_;
};

} // namespace gubbins::remote
