#include "modules/redline/keyboard_tip.h"

#include <algorithm>

#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/memory.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

namespace gubbins {

namespace {

constexpr float RING_WIDTH = 2.0f;
constexpr float TIP_WIDTH = 320.0f;
constexpr float TIP_GAP = 6.0f;
/// Over the rows, whose items have an index of 0 or lower.
constexpr int RING_INDEX = 1;

} // namespace

void KeyboardTip::create(godot::Control &owner, const godot::RID &parent) {
	owner_ = &owner;
	ring_.create(parent);
	godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(ring_.rid(), RING_INDEX);
}

void KeyboardTip::make_nodes() {
	panel_ = memnew(godot::PanelContainer);
	panel_->set_theme_type_variation("TooltipPanel");
	panel_->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	// Outside the clip of the panel, which can be narrower than the text needs.
	panel_->set_as_top_level(true);
	label_ = memnew(godot::Label);
	label_->set_theme_type_variation("TooltipLabel");
	label_->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
	// The host translated the text already.
	label_->set_auto_translate_mode(godot::Node::AUTO_TRANSLATE_MODE_DISABLED);
	panel_->add_child(label_);
	owner_->add_child(panel_, false, godot::Node::INTERNAL_MODE_BACK);
}

void KeyboardTip::show(const godot::Rect2 &target, const godot::String &text, const godot::Color &ring, float scale) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(ring_.rid());
	const float width = std::max(1.0f, RING_WIDTH * scale);
	const godot::Rect2 edge = target.grow(-width * 0.5f);
	const godot::Vector2 right(edge.size.x, 0.0f);
	const godot::Vector2 down(0.0f, edge.size.y);
	godot::PackedVector2Array points;
	// The last side starts again at the first corner and passes it, so that corner is closed.
	for (const godot::Vector2 &point : { edge.position, edge.position + right, edge.get_end(), edge.position + down, edge.position, edge.position + right * 0.5f }) {
		points.push_back(point);
	}
	godot::PackedColorArray colours;
	colours.push_back(ring);
	server->canvas_item_add_polyline(ring_.rid(), points, colours, width);
	if (text.is_empty()) {
		if (panel_ != nullptr) {
			panel_->hide();
		}
		return;
	}
	if (panel_ == nullptr) {
		make_nodes();
	}
	label_->set_text(text);
	label_->set_custom_minimum_size(godot::Vector2(TIP_WIDTH * scale, 0.0f));
	panel_->show();
	panel_->reset_size();
	const godot::Transform2D place = owner_->get_global_transform();
	const godot::Vector2 size = panel_->get_size();
	const godot::Vector2 screen = owner_->get_viewport_rect().size;
	const float gap = TIP_GAP * scale;
	const godot::Vector2 under = place.xform(target.position + down + godot::Vector2(0.0f, gap));
	const godot::Vector2 over = place.xform(target.position) - godot::Vector2(0.0f, size.y + gap);
	godot::Vector2 at = under.y + size.y <= screen.y || over.y < 0.0f ? under : over;
	at.x = std::clamp(at.x, 0.0f, std::max(0.0f, screen.x - size.x));
	panel_->set_global_position(at);
}

void KeyboardTip::hide() {
	godot::RenderingServer::get_singleton()->canvas_item_clear(ring_.rid());
	if (panel_ != nullptr) {
		panel_->hide();
	}
}

} // namespace gubbins
