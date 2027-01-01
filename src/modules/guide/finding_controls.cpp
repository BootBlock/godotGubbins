#include "modules/guide/finding_controls.h"

#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/core/memory.hpp>

namespace gubbins {

godot::Label *new_label(const godot::String &name) {
	godot::Label *label = memnew(godot::Label);
	label->set_name(name);
	return label;
}

godot::Label *new_text(const godot::String &name) {
	godot::Label *label = new_label(name);
	label->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
	label->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	return label;
}

godot::ScrollContainer *new_pane(const godot::String &name) {
	godot::ScrollContainer *pane = memnew(godot::ScrollContainer);
	pane->set_name(name);
	pane->set_horizontal_scroll_mode(godot::ScrollContainer::SCROLL_MODE_DISABLED);
	return pane;
}

godot::VBoxContainer *new_column(const godot::String &name) {
	godot::VBoxContainer *column = memnew(godot::VBoxContainer);
	column->set_name(name);
	column->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	return column;
}

godot::HBoxContainer *new_line(const godot::String &name) {
	godot::HBoxContainer *line = memnew(godot::HBoxContainer);
	line->set_name(name);
	line->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	return line;
}

godot::Label *new_badge(const godot::String &name, godot::BitField<godot::Control::SizeFlags> vertical) {
	godot::Label *badge = new_label(name);
	badge->set_v_size_flags(vertical);
	badge->set_vertical_alignment(godot::VERTICAL_ALIGNMENT_CENTER);
	return badge;
}

} // namespace gubbins
