#pragma once

#include <optional>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"

namespace godot {
class Label;
class PanelContainer;
} // namespace godot

namespace gubbins {

/// The ring round the part of a panel that the keyboard is on, and the tooltip of that part, which the engine shows only
/// to a pointer. Its two nodes are made at the first use of the keyboard.
class KeyboardTip {
public:
	/// Makes the ring's item over the content of `owner`, which outlives this.
	void create(godot::Control &owner, const godot::RID &parent);

	/// Shows the ring round `target` (in the owner's coordinates), and `text` under it or, without room there, over it. Does nothing where
	/// both show so already.
	void show(const godot::Rect2 &target, const godot::String &text, const godot::Color &ring, float scale);
	void hide();

private:
	/// What it shows, and where its owner and the edges of the screen were.
	struct Shown {
		godot::Rect2 target;
		godot::String text;
		godot::Color ring;
		float scale;
		godot::Transform2D place;
		godot::Vector2 screen;

		bool operator==(const Shown &) const = default;
	};

	void make_nodes();

	godot::Control *owner_ = nullptr;
	godot::PanelContainer *panel_ = nullptr;
	godot::Label *label_ = nullptr;
	draw::CanvasItem ring_;
	/// Nothing while it is hidden.
	std::optional<Shown> shown_;
	godot::Ref<godot::StyleBoxFlat> ring_box_;
};

} // namespace gubbins
