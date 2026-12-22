#include "modules/redline/gubbins_panel_view.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include "core/changed_signal.h"
#include "core/load_resource.h"

namespace gubbins {

namespace {

// The panel's spacing, in the board's units before its scale.
constexpr float PADDING = 8.0f;
constexpr float ROW_GAP = 3.0f;
constexpr float TAB_GAP = 16.0f;
/// The space between two lines of tab titles, when they wrap.
constexpr float TAB_LINE_GAP = 4.0f;
constexpr float HEADING_SPACE = 6.0f;
constexpr float MARKER_RADIUS = 2.5f;
constexpr float SCROLL_LINES = 3.0f;
constexpr float MINIMUM_WIDTH = 240.0f;
constexpr float MINIMUM_HEIGHT = 160.0f;
/// How far left of the worst cost the footer's mean cost ends, in value widths.
constexpr float FOOTER_MEAN_SHIFT = 0.75f;

} // namespace

void GubbinsPanelView::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_layout", "layout"), &GubbinsPanelView::set_layout);
	ClassDB::bind_method(D_METHOD("get_layout"), &GubbinsPanelView::get_layout);
	ClassDB::bind_method(D_METHOD("set_current_tab", "tab"), &GubbinsPanelView::set_current_tab);
	ClassDB::bind_method(D_METHOD("get_current_tab"), &GubbinsPanelView::get_current_tab);
	ClassDB::bind_method(D_METHOD("get_tab_count"), &GubbinsPanelView::get_tab_count);
	ClassDB::bind_method(D_METHOD("set_show_background", "show"), &GubbinsPanelView::set_show_background);
	ClassDB::bind_method(D_METHOD("get_show_background"), &GubbinsPanelView::get_show_background);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "layout", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsLayout"),
			"set_layout", "get_layout");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_tab", godot::PROPERTY_HINT_RANGE, "0,64"), "set_current_tab",
			"get_current_tab");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_background"), "set_show_background", "get_show_background");
}

GubbinsPanelView::GubbinsPanelView() {
	set_clip_contents(true);
	const godot::RID own = get_canvas_item();
	tab_bar_.create(own);
	body_.create(own);
	markers_.create(body_.rid());
	footer_label_.create(own_text());
	footer_mean_.create(own_text());
	footer_worst_.create(own_text());
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_set_clip(body_.rid(), true);
	server->canvas_item_set_draw_index(markers_.rid(), DRAW_MARKERS);
}

void GubbinsPanelView::_notification(int p_what) {
	if (p_what == NOTIFICATION_MOUSE_EXIT) {
		tooltip_.hide();
		hovered_row_ = -1;
		hovered_mark_ = -1;
		hovered_text_ = godot::String();
	}
}

void GubbinsPanelView::set_layout(const godot::Ref<GubbinsLayout> &layout) {
	layout_ = layout;
	current_tab_ = 0;
	show_tab();
}

void GubbinsPanelView::set_current_tab(int32_t tab) {
	if (tab == current_tab_) {
		return;
	}
	current_tab_ = std::max(0, tab);
	scroll_ = 0.0f;
	show_tab();
}

int32_t GubbinsPanelView::get_tab_count() const {
	return shown_layout_.is_valid() ? static_cast<int32_t>(shown_layout_->get_tabs().size()) : 0;
}

void GubbinsPanelView::set_show_background(bool show) {
	show_background_ = show;
	if (is_active()) {
		lay_out();
	}
}

void GubbinsPanelView::on_activating() {
	if (shown_layout_.is_null()) {
		show_tab();
	}
}

void GubbinsPanelView::on_active_changed(bool active) {
	listen_to_changed(shown_layout_, callable_mp(this, &GubbinsPanelView::on_layout_changed), active);
	if (active) {
		footer_clock_.reset();
	} else {
		tooltip_.hide();
	}
}

void GubbinsPanelView::on_layout_changed() {
	show_tab();
}

void GubbinsPanelView::show_tab() {
	const godot::Ref<GubbinsLayout> layout =
			layout_.is_valid() ? layout_ : load_if_exists<GubbinsLayout>(GubbinsLayout::DEFAULT_PATH);
	rebind_changed(shown_layout_, layout, callable_mp(this, &GubbinsPanelView::on_layout_changed), is_active());
	const int32_t tabs = get_tab_count();
	current_tab_ = tabs > 0 ? std::min(current_tab_, tabs - 1) : 0;
	godot::PackedStringArray items;
	if (tabs > 0) {
		const godot::Ref<GubbinsLayoutTab> tab = shown_layout_->get_tabs()[current_tab_];
		if (tab.is_valid()) {
			items = tab->get_items();
		}
	}
	set_items(items);
}

void GubbinsPanelView::on_built() {
	// The tab titles, shaped once a build.
	const int32_t tabs = get_tab_count();
	tab_titles_.resize(static_cast<std::size_t>(tabs));
	for (int32_t index = 0; index < tabs; ++index) {
		draw::TextCell &title = tab_titles_[static_cast<std::size_t>(index)];
		if (!title.created()) {
			title.create(own_text());
		}
		const godot::Ref<GubbinsLayoutTab> tab = shown_layout_->get_tabs()[index];
		const godot::String text = tab.is_valid() ? host()->translate(tab->get_title_key()) : godot::String("?");
		if (title.show_text(text, colour(index == current_tab_ ? ROLE_ACCENT : ROLE_TEXT_MUTED), text_style())) {
			count_text_write();
		}
	}
	if (footer_label_.show_text(host()->translate("Panel cost, mean and worst"), colour(ROLE_TEXT_MUTED),
				text_style())) {
		count_text_write();
	}
	update_minimum_size();
}

float GubbinsPanelView::tab_line_height() const {
	// A title and its underline, which sits a pixel below the text and is two high.
	return line_height() + scaled(3.0f);
}

float GubbinsPanelView::body_top() const {
	const float lines = static_cast<float>(std::max(tab_lines_, 1));
	return scaled(PADDING) + lines * tab_line_height() + (lines - 1.0f) * scaled(TAB_LINE_GAP) +
			scaled(PADDING) * 0.75f - scaled(3.0f);
}

float GubbinsPanelView::body_height() const {
	const float footer = line_height() + scaled(PADDING) * 1.5f;
	return std::max(0.0f, get_size().y - body_top() - footer);
}

void GubbinsPanelView::place_rows() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const godot::Vector2 size = get_size();
	draw_background(size, show_background_);
	place_tabs();

	const float padding = scaled(PADDING);
	const float gap = scaled(ROW_GAP);
	const float top = body_top();
	const float height = body_height();
	server->canvas_item_set_transform(body_.rid(), godot::Transform2D(0.0f, godot::Vector2(0.0f, top)));
	server->canvas_item_set_custom_rect(body_.rid(), true, godot::Rect2(0.0f, 0.0f, size.x, height));

	// Measure the content first, so the scroll is clamped before any row is placed.
	float content = 0.0f;
	for (const Row &row : rows()) {
		const bool heading = row.kind() == FigureKind::HEADING;
		content += (heading && content > 0.0f ? scaled(HEADING_SPACE) : 0.0f) + row_height(row) + gap;
	}
	content_height_ = content;
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, content_height_ - height));

	float y = -scroll_;
	for (Row &row : rows()) {
		const bool heading = row.kind() == FigureKind::HEADING;
		if (heading && y > -scroll_) {
			y += scaled(HEADING_SPACE);
		}
		row.rect = godot::Rect2(padding, y, std::max(0.0f, size.x - padding * 2.0f), row_height(row));
		place_row(row, row.rect.get_end().y > 0.0f && row.rect.position.y < height);
		y += row.rect.size.y + gap;
	}
	draw_markers();
	place_footer();
}

void GubbinsPanelView::place_tabs() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(tab_bar_.rid());
	const float padding = scaled(PADDING);
	const float right = get_size().x - padding;
	const float line_step = tab_line_height() + scaled(TAB_LINE_GAP);
	// Titles that do not fit the width wrap to a line of their own, so every tab stays in sight at any scale.
	tab_rects_.resize(tab_titles_.size());
	tab_lines_ = tab_titles_.empty() ? 0 : 1;
	float x = padding;
	float y = padding;
	for (std::size_t index = 0; index < tab_titles_.size(); ++index) {
		draw::TextCell &title = tab_titles_[index];
		if (x > padding && x + title.width() > right) {
			x = padding;
			y += line_step;
			++tab_lines_;
		}
		tab_rects_[index] = godot::Rect2(x, y, title.width(), tab_line_height());
		title.move_to(godot::Vector2(x, y));
		if (static_cast<int32_t>(index) == current_tab_) {
			server->canvas_item_add_rect(tab_bar_.rid(),
					godot::Rect2(x, y + line_height() + scaled(1.0f), title.width(), scaled(2.0f)), colour(ROLE_ACCENT));
		}
		x += title.width() + scaled(TAB_GAP);
	}
}

void GubbinsPanelView::place_footer() {
	const float padding = scaled(PADDING);
	const godot::Vector2 size = get_size();
	const float y = size.y - padding - line_height();
	footer_label_.move_to(godot::Vector2(padding, y));
	footer_worst_.move_to(godot::Vector2(padding, y));
	footer_mean_.move_to(godot::Vector2(padding, y));
	// A placement shows the whole footer at once: it redraws everything anyway.
	write_footer(FOOTER_WORST);
	write_footer(FOOTER_MEAN);
}

void GubbinsPanelView::on_worked(int64_t now_usec, int64_t frame_usec) {
	// A table puts its rows in a new order under a pointer that rests.
	if (hovered_row_ >= 0 && hovered_row_ < static_cast<int64_t>(rows().size()) &&
			rows()[static_cast<std::size_t>(hovered_row_)].kind() == FigureKind::TABLE) {
		hover(hovered_at_);
	}
	if (footer_clock_.due(now_usec)) {
		footer_spread_.start(FOOTER_CELLS, now_usec, footer_clock_.interval());
	}
	for (std::size_t count = footer_spread_.take(now_usec, frame_usec); count > 0; --count) {
		write_footer(footer_cursor_);
		footer_cursor_ = static_cast<FooterCell>((footer_cursor_ + 1) % FOOTER_CELLS);
	}
}

void GubbinsPanelView::write_footer(FooterCell cell) {
	const float right = get_size().x - scaled(PADDING) * 2.0f;
	const godot::Color &shown = colour(ROLE_TEXT_MUTED);
	const bool wrote = cell == FOOTER_WORST
			? footer_worst_.show_value(static_cast<double>(get_self_time_worst_usec()) / 1000.0,
					  logic::ValueUnit::MILLISECONDS, 3, shown, text_style(), right)
			: footer_mean_.show_value(get_self_time_mean_usec() / 1000.0, logic::ValueUnit::MILLISECONDS, 3, shown,
					  text_style(), right - value_width() * FOOTER_MEAN_SHIFT);
	if (wrote) {
		count_text_write();
	}
}

void GubbinsPanelView::draw_markers() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(markers_.rid());
	const godot::Ref<GubbinsPins> pins = get_pins();
	const float radius = scaled(MARKER_RADIUS);
	for (const Row &row : rows()) {
		if (row.in_view && pins->has(row.id)) {
			server->canvas_item_add_circle(markers_.rid(),
					godot::Vector2(row.rect.position.x * 0.5f, row.rect.position.y + line_height() * 0.5f), radius,
					colour(ROLE_ACCENT));
		}
	}
}

void GubbinsPanelView::on_pins_changed() {
	draw_markers();
}

int64_t GubbinsPanelView::row_at(const godot::Vector2 &position) const {
	const godot::Vector2 in_body = position - godot::Vector2(0.0f, body_top());
	if (in_body.y < 0.0f || in_body.y >= body_height()) {
		return -1;
	}
	const std::vector<Row> &shown = rows();
	for (std::size_t index = 0; index < shown.size(); ++index) {
		const godot::Rect2 &rect = shown[index].rect;
		if (shown[index].in_view && in_body.y >= rect.position.y && in_body.y < rect.get_end().y) {
			return static_cast<int64_t>(index);
		}
	}
	return -1;
}

int32_t GubbinsPanelView::tab_at(const godot::Vector2 &position) const {
	for (std::size_t index = 0; index < tab_rects_.size(); ++index) {
		if (tab_rects_[index].has_point(position)) {
			return static_cast<int32_t>(index);
		}
	}
	return -1;
}

void GubbinsPanelView::_gui_input(const godot::Ref<godot::InputEvent> &p_event) {
	const godot::Ref<godot::InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->is_pressed()) {
		const godot::Vector2 at = button->get_position();
		switch (button->get_button_index()) {
			case godot::MOUSE_BUTTON_LEFT: {
				const int32_t tab = tab_at(at);
				if (tab >= 0) {
					set_current_tab(tab);
					accept_event();
				}
				break;
			}
			case godot::MOUSE_BUTTON_RIGHT: {
				const int64_t row = row_at(at);
				if (row >= 0 && rows()[static_cast<std::size_t>(row)].figure.has_value() &&
						rows()[static_cast<std::size_t>(row)].kind() != FigureKind::HEADING) {
					const godot::Ref<GubbinsPins> pins = get_pins();
					pins->toggle(rows()[static_cast<std::size_t>(row)].id);
					if (pins == GubbinsPins::get_shared()) {
						GubbinsPins::save_shared();
					}
					accept_event();
				}
				break;
			}
			case godot::MOUSE_BUTTON_WHEEL_UP:
			case godot::MOUSE_BUTTON_WHEEL_DOWN: {
				const float step = line_height() * SCROLL_LINES;
				scroll_ += button->get_button_index() == godot::MOUSE_BUTTON_WHEEL_UP ? -step : step;
				lay_out();
				accept_event();
				break;
			}
			default:
				break;
		}
		return;
	}
	const godot::Ref<godot::InputEventMouseMotion> motion = p_event;
	if (motion.is_null()) {
		return;
	}
	hover(motion->get_position());
}

void GubbinsPanelView::hover(const godot::Vector2 &position) {
	hovered_at_ = position;
	int64_t row = -1;
	int64_t mark = -1;
	const godot::String text = tooltip_at(position, row, mark);
	if (row == hovered_row_ && mark == hovered_mark_ && text == hovered_text_) {
		return;
	}
	tooltip_.hide();
	hovered_row_ = row;
	hovered_mark_ = mark;
	hovered_text_ = text;
	if (row < 0 || text.is_empty()) {
		return;
	}
	godot::Rect2 rect = rows()[static_cast<std::size_t>(row)].rect;
	rect.position += get_global_position() + godot::Vector2(0.0f, body_top());
	// Where the host shows none, `_get_tooltip` gives Godot's own the same text.
	tooltip_.show(host(), text, rect);
}

godot::String GubbinsPanelView::tooltip_at(const godot::Vector2 &position, int64_t &row, int64_t &mark) const {
	row = row_at(position);
	mark = -1;
	if (row < 0) {
		return godot::String();
	}
	const Row &hovered = rows()[static_cast<std::size_t>(row)];
	const godot::Vector2 in_body = position - godot::Vector2(0.0f, body_top());
	if (hovered.kind() == FigureKind::TABLE) {
		// A text the table cuts short is told whole.
		mark = hovered.table.line_at(in_body.y);
		const godot::String whole = hovered.table.cut_text(mark);
		return whole.is_empty() ? hovered.figure->tooltip : whole;
	}
	mark = mark_at(hovered, in_body);
	if (mark >= 0) {
		const godot::String marked = mark_tooltip(hovered, in_body);
		if (!marked.is_empty()) {
			return marked;
		}
	}
	return hovered.figure.has_value() ? hovered.figure->tooltip : godot::String();
}

godot::String GubbinsPanelView::_get_tooltip(const godot::Vector2 &p_at_position) const {
	if (tooltip_.is_host_shown()) {
		return godot::String();
	}
	int64_t row = -1;
	int64_t mark = -1;
	return tooltip_at(p_at_position, row, mark);
}

int64_t GubbinsPanelView::own_draw_item_count() const {
	// The tab bar, the body and the markers, and any title or footer text its batch cannot draw.
	int64_t count = 3;
	for (const draw::TextCell &title : tab_titles_) {
		count += title.owns_item() ? 1 : 0;
	}
	for (const draw::TextCell *cell : { &footer_label_, &footer_mean_, &footer_worst_ }) {
		count += cell->owns_item() ? 1 : 0;
	}
	return count;
}

godot::Vector2 GubbinsPanelView::_get_minimum_size() const {
	const float padding = scaled(PADDING);
	// A row: its label and its value, a padding apart, inside the side paddings.
	const float rows = padding * 3.0f + widest_label() + column_width();
	// The footer: its label and its two values, a padding apart; the values end two paddings from the right edge.
	const float footer = padding * 4.0f + footer_label_.width() + value_width() * (1.0f + FOOTER_MEAN_SHIFT);
	return godot::Vector2(std::max({ scaled(MINIMUM_WIDTH), rows, footer }), scaled(MINIMUM_HEIGHT));
}

} // namespace gubbins
