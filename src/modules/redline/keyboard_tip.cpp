#include "modules/redline/keyboard_tip.h"

#include <algorithm>
#include <cmath>

#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/memory.hpp>

namespace gubbins {

namespace {

constexpr float RING_WIDTH = 2.0f;
/// The corners of a card, which the ring follows.
constexpr float RING_CORNER = 8.0f;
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
	const Shown next{ target, text, ring, scale, owner_->get_global_transform(), owner_->get_viewport_rect().size };
	if (shown_ == next) {
		return;
	}
	shown_ = next;
	godot::RenderingServer::get_singleton()->canvas_item_clear(ring_.rid());
	const float width = std::max(1.0f, RING_WIDTH * scale);
	if (ring_box_.is_null()) {
		ring_box_.instantiate();
		ring_box_->set_draw_center(false);
	}
	ring_box_->set_border_color(ring);
	ring_box_->set_border_width_all(static_cast<std::int32_t>(std::round(width)));
	ring_box_->set_corner_radius_all(static_cast<std::int32_t>(std::round(RING_CORNER * scale)));
	ring_box_->draw(ring_.rid(), target);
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
	const godot::Transform2D &place = next.place;
	const godot::Vector2 size = panel_->get_size();
	const godot::Vector2 &screen = next.screen;
	const float gap = TIP_GAP * scale;
	const godot::Vector2 under = place.xform(target.position + godot::Vector2(0.0f, target.size.y + gap));
	const godot::Vector2 over = place.xform(target.position) - godot::Vector2(0.0f, size.y + gap);
	godot::Vector2 at = under.y + size.y <= screen.y || over.y < 0.0f ? under : over;
	at.x = std::clamp(at.x, 0.0f, std::max(0.0f, screen.x - size.x));
	panel_->set_global_position(at);
}

void KeyboardTip::hide() {
	if (!shown_.has_value()) {
		return;
	}
	shown_.reset();
	godot::RenderingServer::get_singleton()->canvas_item_clear(ring_.rid());
	if (panel_ != nullptr) {
		panel_->hide();
	}
}

} // namespace gubbins
