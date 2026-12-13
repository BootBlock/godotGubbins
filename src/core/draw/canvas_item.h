#pragma once

#include <utility>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace gubbins::draw {

/// One canvas item of the rendering server, owned: made under a parent and freed with its owner, so a widget re-records
/// only its own small item and a view that goes leaves none behind.
class CanvasItem {
public:
	CanvasItem() = default;
	~CanvasItem() { reset(); }

	CanvasItem(const CanvasItem &) = delete;
	CanvasItem &operator=(const CanvasItem &) = delete;
	CanvasItem(CanvasItem &&other) noexcept : rid_(std::exchange(other.rid_, godot::RID())) {}
	CanvasItem &operator=(CanvasItem &&other) noexcept {
		if (this != &other) {
			reset();
			rid_ = std::exchange(other.rid_, godot::RID());
		}
		return *this;
	}

	/// Makes the item under `parent`, freeing any it held.
	void create(const godot::RID &parent) {
		reset();
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		rid_ = server->canvas_item_create();
		server->canvas_item_set_parent(rid_, parent);
	}

	/// Frees the item, if it holds one.
	void reset() {
		if (rid_.is_valid()) {
			godot::RenderingServer::get_singleton()->free_rid(rid_);
			rid_ = godot::RID();
		}
	}

	/// Places the item at `position` in its parent, if it holds one.
	void move_to(const godot::Vector2 &position) {
		if (rid_.is_valid()) {
			godot::RenderingServer::get_singleton()->canvas_item_set_transform(rid_, godot::Transform2D(0.0f, position));
		}
	}

	/// Shows or hides the item, if it holds one.
	void set_visible(bool visible) {
		if (rid_.is_valid()) {
			godot::RenderingServer::get_singleton()->canvas_item_set_visible(rid_, visible);
		}
	}

	bool exists() const { return rid_.is_valid(); }
	const godot::RID &rid() const { return rid_; }

private:
	godot::RID rid_;
};

} // namespace gubbins::draw
