#include "modules/guide/finding_row.h"

#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/h_flow_container.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/panel.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/memory.hpp>

#include "core/gubbins_ui_theme.h"
#include "modules/guide/finding_controls.h"

namespace gubbins {

namespace {

/// The selected row's accent bar: its width, and how far in from the row's top and bottom it ends.
constexpr float BAR_WIDTH = 2.0f;
constexpr float BAR_INSET = 8.0f;
/// The least width of a line's text beside what stands at its right edge: the cost, or the actions.
constexpr float TEXT_LEAST_WIDTH = 220.0f;
constexpr int32_t META_LINES = 2;

/// A line that breaks in a narrow view, each of its parts at the right edge.
godot::HFlowContainer *new_flow(const char *name) {
	godot::HFlowContainer *flow = memnew(godot::HFlowContainer);
	flow->set_name(name);
	flow->set_alignment(godot::FlowContainer::ALIGNMENT_END);
	flow->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	return flow;
}

} // namespace

void FindingRow::build(godot::Control &list, int64_t index, const godot::Ref<godot::ButtonGroup> &group, const Calls &calls) {
	// The slot holds the row at its top, at the row's full width and height; the slot's own height is the share of it
	// the list shows (all of it, but while a new finding's row eases open).
	slot = memnew(godot::Control);
	slot->set_name(godot::String("Row") + godot::String::num_int64(index));
	slot->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	list.add_child(slot);
	box = memnew(godot::PanelContainer);
	box->set_name("Box");
	box->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW);
	box->set_anchors_and_offsets_preset(godot::Control::PRESET_TOP_WIDE);
	// The row is hovered while the pointer is over any part of it (its buttons let the pointer through).
	box->set_mouse_filter(godot::Control::MOUSE_FILTER_PASS);
	box->connect("mouse_entered", calls.entered.bind(index));
	box->connect("mouse_exited", calls.exited.bind(index));
	box->connect("minimum_size_changed", calls.resized.bind(index));
	slot->add_child(box);

	hover.build(*box, GubbinsUiTheme::TYPE_ROW_HOVER, "Hover", false);
	godot::Panel *selection = selected.build(*box, GubbinsUiTheme::TYPE_ROW_SELECTED, "Selected", false);
	godot::Panel *bar = memnew(godot::Panel);
	bar->set_name("Bar");
	bar->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW_BAR);
	bar->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	bar->set_anchor(godot::SIDE_BOTTOM, 1.0f);
	bar->set_offset(godot::SIDE_TOP, BAR_INSET);
	bar->set_offset(godot::SIDE_RIGHT, BAR_WIDTH);
	bar->set_offset(godot::SIDE_BOTTOM, -BAR_INSET);
	selection->add_child(bar);

	select = memnew(godot::Button);
	select->set_name("Select");
	select->set_toggle_mode(true);
	select->set_button_group(group);
	select->set_flat(true);
	select->set_mouse_filter(godot::Control::MOUSE_FILTER_PASS);
	select->connect("pressed", calls.selected.bind(index));
	select->connect("mouse_entered",
			calls.hovered.bind(index, static_cast<int64_t>(HOVER_SELECT)));
	box->add_child(select);

	godot::MarginContainer *pad = memnew(godot::MarginContainer);
	pad->set_name("Pad");
	pad->set_theme_type_variation(GubbinsUiTheme::TYPE_ROW_CONTENT);
	pad->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	box->add_child(pad);
	godot::VBoxContainer *body = new_column("Body");
	body->set_theme_type_variation(GubbinsUiTheme::TYPE_LIST);
	body->set_mouse_filter(godot::Control::MOUSE_FILTER_IGNORE);
	pad->add_child(body);

	// Line 1: the severity, the whole title and the cost at the right edge. In a view too narrow for both, the cost goes to
	// a line of its own, so the title keeps its width.
	godot::HFlowContainer *head = new_flow("Head");
	body->add_child(head);
	godot::HBoxContainer *line = new_line("Line");
	line->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	line->set_custom_minimum_size(godot::Vector2(TEXT_LEAST_WIDTH, 0.0f));
	head->add_child(line);
	severity = new_badge("Severity", godot::Control::SIZE_SHRINK_BEGIN);
	line->add_child(severity);
	title = new_text("Title");
	title->set_theme_type_variation(GubbinsUiTheme::TYPE_TITLE);
	line->add_child(title);
	godot::HBoxContainer *figure = new_line("Figure");
	figure->set_theme_type_variation(GubbinsUiTheme::TYPE_FIGURE);
	figure->set_v_size_flags(godot::Control::SIZE_SHRINK_BEGIN);
	head->add_child(figure);
	cost = new_label("Cost");
	cost->set_theme_type_variation(GubbinsUiTheme::TYPE_COST);
	figure->add_child(cost);
	unit = new_label("Unit");
	unit->set_theme_type_variation(GubbinsUiTheme::TYPE_UNIT);
	figure->add_child(unit);

	// Line 2: what helps to choose a finding, and the actions at the right edge. In a view too narrow for both, the
	// actions go to lines of their own, so they never widen the row.
	godot::HFlowContainer *footer = new_flow("Footer");
	body->add_child(footer);
	godot::HBoxContainer *about = new_line("About");
	about->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	about->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	about->set_custom_minimum_size(godot::Vector2(TEXT_LEAST_WIDTH, 0.0f));
	footer->add_child(about);
	state = new_badge("State", godot::Control::SIZE_SHRINK_BEGIN);
	about->add_child(state);
	// A second line where the row is too narrow for one. The detail tells it whole too.
	meta = new_label("Meta");
	meta->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
	meta->set_max_lines_visible(META_LINES);
	meta->set_text_overrun_behavior(godot::TextServer::OVERRUN_TRIM_ELLIPSIS);
	meta->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	meta->set_theme_type_variation(GubbinsUiTheme::TYPE_META);
	meta->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	about->add_child(meta);
	copy = add_action(*footer, copy_hover, "Copy", HOVER_COPY,
			calls.copied, index, calls);
	rewrite = add_action(*footer, rewrite_hover, "Rewrite", HOVER_REWRITE,
			calls.rewritten, index, calls);
	rewrite->hide();
}

godot::Button *FindingRow::add_action(godot::Control &parent, EasedLayer &layer, const godot::String &name,
		FindingPart part, const godot::Callable &pressed, int64_t index, const Calls &calls) {
	const auto which = static_cast<int64_t>(part);
	godot::Button *button = memnew(godot::Button);
	button->set_name(name);
	button->set_theme_type_variation(GubbinsUiTheme::TYPE_GHOST_BUTTON);
	button->set_mouse_filter(godot::Control::MOUSE_FILTER_PASS);
	button->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	button->connect("pressed", pressed.bind(index));
	button->connect("mouse_entered", calls.hovered.bind(index, which));
	button->connect("mouse_entered",
			calls.action_hovered.bind(index, which, true));
	button->connect("mouse_exited",
			calls.action_hovered.bind(index, which, false));
	layer.build(*button, GubbinsUiTheme::TYPE_GHOST_HIGHLIGHT, "Hover", true);
	parent.add_child(button);
	return button;
}

} // namespace gubbins
