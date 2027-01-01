#pragma once

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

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

	/// Shows the ring round `target` (in the owner's coordinates), and `text` under it or, without room there, over it.
	void show(const godot::Rect2 &target, const godot::String &text, const godot::Color &ring, float scale);
	void hide();

private:
	void make_nodes();

	godot::Control *owner_ = nullptr;
	godot::PanelContainer *panel_ = nullptr;
	godot::Label *label_ = nullptr;
	draw::CanvasItem ring_;
	godot::Ref<godot::StyleBoxFlat> ring_box_;
};

} // namespace gubbins
