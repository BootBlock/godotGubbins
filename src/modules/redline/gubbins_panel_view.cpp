#include "modules/redline/gubbins_panel_view.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <string_view>

#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include "core/agent_link.h"
#include "core/changed_signal.h"
#include "core/load_resource.h"
#include "core/logic/card_flow.h"
#include "core/motion.h"
#include "core/text.h"

namespace gubbins {

namespace {

// The panel's spacing, in the board's units before its scale, where the theme does not set it.
/// A tab's height, and the space between two lines of tab titles when they wrap.
constexpr float TAB_HEIGHT = 32.0f;
constexpr float TAB_LINE_GAP = 4.0f;
/// The inset of a title in its tab, each side, where the theme's tab hover style gives none.
constexpr float TAB_INSET = 12.0f;
/// The hover's fill, inset from the top and the bottom of its tab, clear of the indicator.
constexpr float HOVER_INSET = 4.0f;
/// The indicator's thickness.
constexpr float INDICATOR_HEIGHT = 2.0f;
/// The space from the tab bar's separator to the first row, and from the last row to the footer's separator.
constexpr float BODY_GAP = 12.0f;
constexpr float FOOTER_ABOVE = 8.0f;
/// The space from the footer's separator to its line.
constexpr float FOOTER_BELOW = 8.0f;
/// How far the ring of the keyboard stays from the footer's text at each side.
constexpr float FOOTER_RING_ROOM = 6.0f;
/// How far the new tab's rows rise as they fade in.
constexpr float CONTENT_RISE = 4.0f;
constexpr float SCROLL_LINES = 3.0f;
/// The width of the scroll bar, which stands in the space at the right of the rows, and how far beside it a pointer takes it.
constexpr float SCROLL_BAR_WIDTH = 4.0f;
constexpr float SCROLL_BAR_REACH = 5.0f;
/// How strong the bar is, as the alpha of the quiet text's colour.
constexpr float SCROLL_BAR_ALPHA = 0.7f;
constexpr float MINIMUM_WIDTH = 240.0f;
constexpr float MINIMUM_HEIGHT = 160.0f;
/// The least width of a card that shares its line.
constexpr float LEAST_HALF = 150.0f;
/// The space between the footer's label and its costs.
constexpr float FOOTER_GAP = 8.0f;
/// The widest cost that the footer makes room for.
constexpr std::string_view WIDEST_COST = "88.888 ms";
/// What the costs in the footer count, and what they leave out.
constexpr const char *COST_TOOLTIP =
		"The panel cost is the processor time of the panel in one frame: the mean and the worst of the last 10 seconds. "
		"It does not include the time of a click or a key, for example to change the tab. It does not include the graphics card.";

godot::Rect2 lerp_rect(const godot::Rect2 &from, const godot::Rect2 &to, float weight) {
	return godot::Rect2(from.position.lerp(to.position, weight), from.size.lerp(to.size, weight));
}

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
	ClassDB::bind_method(D_METHOD("get_indicator_rect"), &GubbinsPanelView::get_indicator_rect);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "layout", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsLayout"),
			"set_layout", "get_layout");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_tab", godot::PROPERTY_HINT_RANGE, "0,64"), "set_current_tab",
			"get_current_tab");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_background"), "set_show_background", "get_show_background");
}

GubbinsPanelView::GubbinsPanelView() {
	set_clip_contents(true);
	set_focus_mode(FOCUS_ALL);
	const godot::RID &content = content_item();
	// The hover's fill under the background's children, so under the titles whatever their draw order.
	tab_hover_.create(background_item());
	tab_bar_.create(content);
	indicator_.create(content);
	body_.create(content);
	footer_.create(content);
	footer_text_.create(footer_.rid(), texts());
	scroll_bar_.create(content);
	tip_.create(*this, content);
	tab_titles_.reserve(8);
	footer_label_.create(footer_text_);
	footer_link_.create(footer_text_);
	footer_mean_.create(footer_text_);
	footer_worst_.create(footer_text_);
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_set_clip(body_.rid(), true);
	step_hover(0.0);
}

void GubbinsPanelView::_notification(int p_what) {
	if (p_what == NOTIFICATION_MOUSE_EXIT) {
		hover_tab(-1);
	} else if (p_what == NOTIFICATION_FOCUS_ENTER || p_what == NOTIFICATION_FOCUS_EXIT) {
		show_cursor();
	}
}

void GubbinsPanelView::set_layout(const godot::Ref<GubbinsLayout> &layout) {
	layout_ = layout;
	current_tab_ = 0;
	cursor_ = ON_TABS;
	show_tab();
}

void GubbinsPanelView::set_current_tab(int32_t tab) {
	if (tab == current_tab_) {
		return;
	}
	const godot::Rect2 from = get_indicator_rect();
	// A change on the heels of the last (a title clicked again and again) lands at once.
	const bool eased = is_active() && !retriggered(last_tab_usec_);
	current_tab_ = std::max(0, tab);
	scroll_ = 0.0f;
	cursor_ = ON_TABS;
	easing_tab_ = eased;
	show_tab();
	easing_tab_ = false;
	if (eased) {
		play_tab_change(from);
	} else {
		settle_tab_change();
	}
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
		hovered_tab_ = -1;
	}
}

void GubbinsPanelView::on_layout_changed() {
	cursor_ = ON_TABS;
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

void GubbinsPanelView::read_own_theme() {
	tab_style_.set(font_or("tab_font", label_style().font), label_style().size);
	tab_height_ = std::max(constant_or("tab_height", TAB_HEIGHT), tab_style_.line_height());
	// The tab bar looks like every other tab bar of the theme: its hover is the theme's, and so is its title's inset.
	hover_box_ = box_or_none("tab_hovered", "TabBar");
	const float inset = hover_box_.is_valid() ? hover_box_->get_content_margin(godot::SIDE_LEFT) : -1.0f;
	tab_inset_ = scaled(inset >= 0.0f ? inset : TAB_INSET);
	separator_box_ = box_or_none("separator", "HSeparator");
	// The indicator is the accent's, with round ends.
	if (indicator_box_.is_null()) {
		indicator_box_.instantiate();
	}
	indicator_box_->set_bg_color(colour(ROLE_ACCENT));
	indicator_box_->set_corner_radius_all(std::max(1, static_cast<int32_t>(std::lround(scaled(INDICATOR_HEIGHT) * 0.5f))));
	indicator_box_->set_anti_aliased(true);
	indicator_restyled_ = true;
}

void GubbinsPanelView::on_built() {
	// The rows can be others now, so the place of the keyboard can be no stop any more.
	if (!is_cursor_valid()) {
		cursor_ = ON_TABS;
	}
	// The tab titles, shaped again only when their text or style changed.
	const int32_t tabs = get_tab_count();
	tab_titles_.resize(static_cast<std::size_t>(tabs));
	for (int32_t index = 0; index < tabs; ++index) {
		draw::TextCell &title = tab_titles_[static_cast<std::size_t>(index)];
		if (!title.created()) {
			title.create(own_text());
		}
		const godot::Ref<GubbinsLayoutTab> tab = shown_layout_->get_tabs()[index];
		const godot::String text = tab.is_valid() ? host()->translate(tab->get_title_key()) : godot::String("?");
		if (title.show_text(text, title_colour(index), tab_style_)) {
			count_text_write();
		}
	}
	if (hovered_tab_ >= tabs) {
		hovered_tab_ = -1;
	}
	godot::PackedStringArray later;
	for (int32_t index = 0; index < tabs; ++index) {
		if (const godot::Ref<GubbinsLayoutTab> tab = shown_layout_->get_tabs()[index]; tab.is_valid()) {
			later.append_array(tab->get_items());
		}
	}
	prepare_items(later);
	footer_text_whole_ = host()->translate("Panel cost, mean and worst");
	shown_watches_ = -1;
	write_link();
	update_minimum_size();
}

void GubbinsPanelView::write_link() {
	const auto watches = static_cast<std::int64_t>(AgentLink::held_count());
	const bool is_changing = AgentLink::is_changing();
	if (!AgentLink::is_open() || (watches == shown_watches_ && is_changing == shows_change_)) {
		return;
	}
	shown_watches_ = watches;
	shows_change_ = is_changing;
	const godot::String text = watches == 0 ? host()->translate("Pitwall: open to an agent")
			: is_changing					? host()->translate("An agent changes this game. Click to end.")
											: host()->translate_filled("Agents watch this game: {count}. Click to end.", { { "count", godot::String::num_int64(watches) } });
	link_text_whole_ = text;
	fit_footer();
}

void GubbinsPanelView::fit_footer() {
	// Cut where the panel is narrower than the text, so no text widens the panel that the game sized.
	const float width = get_size().x - padding() * 2.0f;
	const godot::Color &muted = colour(ROLE_TEXT_MUTED);
	const godot::String label = texts().cut(footer_text_whole_, label_style(), footer_stacked_ ? width : width - costs_width(), draw::Cut::END);
	footer_label_cut_ = label != footer_text_whole_;
	if (footer_label_.show_text(label, muted, label_style())) {
		count_text_write();
	}
	const godot::String link = texts().cut(link_text_whole_, label_style(), width, draw::Cut::END);
	footer_link_cut_ = link != link_text_whole_;
	if (footer_link_.show_text(link, shown_watches_ > 0 ? colour(ROLE_TEXT) : muted, label_style())) {
		count_text_write();
	}
}

float GubbinsPanelView::cost_width() const {
	return figure_style().value_width(WIDEST_COST) + scaled(FOOTER_GAP);
}

float GubbinsPanelView::costs_width() const {
	return cost_width() * 2.0f + scaled(FOOTER_GAP);
}

godot::Rect2 GubbinsPanelView::footer_rect() const {
	const float top = frame_target_ - padding() - footer_height() + rule() + scaled(FOOTER_BELOW);
	return godot::Rect2(padding(), top, std::max(0.0f, get_size().x - padding() * 2.0f), frame_target_ - padding() - top);
}

godot::String GubbinsPanelView::footer_about() const {
	godot::PackedStringArray lines;
	if (footer_label_cut_) {
		lines.push_back(footer_text_whole_);
	}
	if (footer_link_cut_) {
		lines.push_back(link_text_whole_);
	}
	for (const std::string &line : AgentLink::held_lines()) {
		lines.push_back(string_of(line));
	}
	lines.push_back(host()->translate(COST_TOOLTIP));
	return godot::String("\n").join(lines);
}

godot::Rect2 GubbinsPanelView::watches_rect() const {
	const godot::Rect2 footer = footer_rect();
	return godot::Rect2(footer.position.x, footer.get_end().y - row_pitch(), footer.size.x, row_pitch());
}

bool GubbinsPanelView::is_on_watches(const godot::Vector2 &position) const {
	const godot::Rect2 line = watches_rect();
	return position.y >= line.position.y && position.y < line.get_end().y && AgentLink::held_count() > 0;
}

const godot::Color &GubbinsPanelView::title_colour(int32_t tab) const {
	return colour(tab == current_tab_ || tab == hovered_tab_ ? ROLE_TEXT : ROLE_TEXT_MUTED);
}

float GubbinsPanelView::rule() const {
	return std::max(1.0f, std::round(scaled(1.0f)));
}

float GubbinsPanelView::body_top() const {
	const float lines = static_cast<float>(std::max(tab_lines_, 1));
	return padding() + lines * tab_height_ + (lines - 1.0f) * scaled(TAB_LINE_GAP) + rule() + scaled(BODY_GAP);
}

float GubbinsPanelView::footer_height() const {
	return rule() + scaled(FOOTER_BELOW) + row_pitch() * ((AgentLink::is_open() ? 2.0f : 1.0f) + (footer_stacked_ ? 1.0f : 0.0f));
}

void GubbinsPanelView::place_rows() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const godot::Vector2 size = get_size();
	// The costs take a line of their own where the label has no room beside them.
	footer_stacked_ = texts().shape(footer_text_whole_, label_style()).width > size.x - this->padding() * 2.0f - costs_width();
	place_tabs();

	const float padding = this->padding();
	const float top = body_top();
	// The cards find their places first, so the body's height and the scroll are known before any row is placed.
	const float width = std::max(0.0f, size.x - padding * 2.0f);
	blocks_.clear();
	for (const Row &row : rows()) {
		const float line_width = line_card_width(row);
		const bool card = row.kind() == FigureKind::VALUE;
		const bool heading = row.kind() == FigureKind::HEADING;
		blocks_.push_back({
				.height = row_height(row),
				.above = space_above(row, false),
				.below = heading || row.kind() == FigureKind::SUMMARY ? 0.0f : card_gap(),
				.least_width = card ? card_width(row) : 0.0f,
				.line_height = line_width > 0.0f ? line_card_height() : 0.0f,
				.line_width = line_width,
				.whole = !card,
		});
	}
	content_height_ = logic::flow_cards(blocks_, width, card_gap(), scaled(LEAST_HALF));
	const float room = std::max(0.0f, size.y - padding - footer_height() - scaled(FOOTER_ABOVE) - top);
	body_height_ = std::min(content_height_, room);
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, content_height_ - body_height_));
	server->canvas_item_set_transform(body_.rid(), godot::Transform2D(0.0f, godot::Vector2(0.0f, top + content_offset_)));
	server->canvas_item_set_custom_rect(body_.rid(), true, godot::Rect2(0.0f, 0.0f, size.x, body_height_));

	for (std::size_t index = 0; index < blocks_.size(); ++index) {
		const logic::CardBlock &block = blocks_[index];
		Row &row = rows()[index];
		row.form = block.in_line ? CardForm::LINE : CardForm::STACKED;
		row.rect = godot::Rect2(std::round(padding + block.x), std::round(block.y - scroll_), std::floor(block.width),
				block.in_line ? block.line_height : block.height);
		place_row(row, row.rect.get_end().y > 0.0f && row.rect.position.y < body_height_);
	}
	godot::Color bar = colour(ROLE_TEXT_MUTED);
	bar.a *= SCROLL_BAR_ALPHA;
	const float bar_width = std::round(scaled(SCROLL_BAR_WIDTH));
	scroll_bar_.place(godot::Rect2(std::round(size.x - (padding + bar_width) * 0.5f), top, bar_width, body_height_),
			{ .content = content_height_, .body = body_height_, .scroll = scroll_ }, bar);
	place_footer();
	// The frame ends under the footer, which follows the rows.
	move_frame(std::min(size.y, top + body_height_ + scaled(FOOTER_ABOVE) + footer_height() + padding));
	show_cursor();
}

void GubbinsPanelView::move_frame(float bottom) {
	frame_target_ = bottom;
	const bool grows = bottom > frame_bottom_;
	const godot::Ref<godot::Tween> tween = easing_tab_ && frame_bottom_ > 0.0f && bottom != frame_bottom_ ?
			motion::start(*this, frame_motion_, grows ? motion::Kind::ROW_EXPAND : motion::Kind::ROW_COLLAPSE,
					motion::Channel::MOVE) :
			godot::Ref<godot::Tween>();
	if (tween.is_null()) {
		motion::stop(frame_motion_);
		step_frame(bottom);
		return;
	}
	tween->tween_method(callable_mp(this, &GubbinsPanelView::step_frame), frame_bottom_, bottom,
			motion::seconds(grows ? motion::Kind::ROW_EXPAND : motion::Kind::ROW_COLLAPSE, motion::Channel::MOVE));
}

void GubbinsPanelView::step_frame(double bottom) {
	frame_bottom_ = static_cast<float>(bottom);
	draw_background(godot::Vector2(get_size().x, frame_bottom_), show_background_);
	footer_.move_to(godot::Vector2(0.0f, frame_bottom_ - padding() - footer_height()));
}

void GubbinsPanelView::place_tabs() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(tab_bar_.rid());
	const float padding = this->padding();
	const float right = get_size().x - padding + tab_inset_;
	const float line_step = tab_height_ + scaled(TAB_LINE_GAP);
	const float title_top = std::floor((tab_height_ - tab_style_.line_height()) * 0.5f);
	// The first title lines up with the rows' labels; titles that do not fit the width wrap to a line of their own, so
	// every tab stays in sight at any scale.
	tab_rects_.resize(tab_titles_.size());
	tab_lines_ = tab_titles_.empty() ? 0 : 1;
	float x = padding;
	float y = padding;
	for (std::size_t index = 0; index < tab_titles_.size(); ++index) {
		draw::TextCell &title = tab_titles_[index];
		const float cell = title.width() + tab_inset_ * 2.0f;
		if (x > padding && x - tab_inset_ + cell > right) {
			x = padding;
			y += line_step;
			++tab_lines_;
		}
		tab_rects_[index] = godot::Rect2(x - tab_inset_, y, cell, tab_height_);
		title.move_to(godot::Vector2(x, y + title_top));
		x += cell;
	}
	// The separator under the bar, across the content.
	const godot::Rect2 separator(padding, y + tab_height_, std::max(0.0f, get_size().x - padding * 2.0f), rule());
	if (separator_box_.is_valid()) {
		separator_box_->draw(tab_bar_.rid(), separator);
	} else {
		godot::Color line = colour(ROLE_TEXT);
		line.a *= 0.06f;
		server->canvas_item_add_rect(tab_bar_.rid(), separator, line);
	}
	draw_indicator();
	draw_hover();
}

godot::Rect2 GubbinsPanelView::indicator_under(int32_t tab) const {
	if (tab < 0 || tab >= static_cast<int32_t>(tab_rects_.size())) {
		return godot::Rect2();
	}
	const godot::Rect2 &cell = tab_rects_[static_cast<std::size_t>(tab)];
	const float height = scaled(INDICATOR_HEIGHT);
	return godot::Rect2(cell.position.x + tab_inset_, cell.get_end().y - height,
			std::max(0.0f, cell.size.x - tab_inset_ * 2.0f), height);
}

void GubbinsPanelView::draw_indicator() {
	const godot::Rect2 target = indicator_under(current_tab_);
	if (indicator_restyled_ || target.size != indicator_to_.size) {
		indicator_restyled_ = false;
		// Recorded at the width it ends at, so it is exactly that once it lands; a slide scales it on the way.
		godot::RenderingServer::get_singleton()->canvas_item_clear(indicator_.rid());
		if (indicator_box_.is_valid() && target.size.x > 0.0f) {
			indicator_box_->draw(indicator_.rid(), godot::Rect2(godot::Vector2(), target.size));
		}
	}
	indicator_to_ = target;
	step_indicator(indicator_progress_);
}

godot::Rect2 GubbinsPanelView::get_indicator_rect() const {
	return lerp_rect(indicator_from_, indicator_to_, indicator_progress_);
}

void GubbinsPanelView::step_indicator(double progress) {
	indicator_progress_ = static_cast<float>(progress);
	const godot::Rect2 shown = get_indicator_rect();
	const float stretch = indicator_to_.size.x > 0.0f ? shown.size.x / indicator_to_.size.x : 1.0f;
	godot::RenderingServer::get_singleton()->canvas_item_set_transform(indicator_.rid(),
			godot::Transform2D(godot::Vector2(stretch, 0.0f), godot::Vector2(0.0f, 1.0f), shown.position));
}

void GubbinsPanelView::play_tab_change(const godot::Rect2 &from) {
	const godot::Ref<godot::Tween> slide =
			motion::start(*this, indicator_motion_, motion::Kind::TAB_INDICATOR, motion::Channel::MOVE);
	if (slide.is_valid() && from.size.x > 0.0f) {
		indicator_from_ = from;
		step_indicator(0.0);
		slide->tween_method(callable_mp(this, &GubbinsPanelView::step_indicator), 0.0, 1.0,
				motion::seconds(motion::Kind::TAB_INDICATOR, motion::Channel::MOVE));
	} else {
		motion::stop(indicator_motion_);
		step_indicator(1.0);
	}
	const godot::Ref<godot::Tween> fade =
			motion::start(*this, content_fade_, motion::Kind::TAB_CONTENT, motion::Channel::FADE);
	if (fade.is_valid()) {
		step_content_fade(0.0);
		fade->tween_method(callable_mp(this, &GubbinsPanelView::step_content_fade), 0.0, 1.0,
				motion::seconds(motion::Kind::TAB_CONTENT, motion::Channel::FADE));
	}
	const godot::Ref<godot::Tween> rise =
			motion::start(*this, content_slide_, motion::Kind::TAB_CONTENT, motion::Channel::MOVE);
	if (rise.is_valid()) {
		const double from_offset = scaled(CONTENT_RISE);
		step_content_slide(from_offset);
		rise->tween_method(callable_mp(this, &GubbinsPanelView::step_content_slide), from_offset, 0.0,
				motion::seconds(motion::Kind::TAB_CONTENT, motion::Channel::MOVE));
	}
}

void GubbinsPanelView::settle_tab_change() {
	// Each runs to its end through its own step; the steps after them hold where no tween ran.
	motion::finish(indicator_motion_);
	motion::finish(content_fade_);
	motion::finish(content_slide_);
	motion::finish(frame_motion_);
	step_indicator(1.0);
	step_content_fade(1.0);
	step_content_slide(0.0);
	if (frame_bottom_ != frame_target_) {
		step_frame(frame_target_);
	}
}

void GubbinsPanelView::step_content_fade(double alpha) {
	godot::RenderingServer::get_singleton()->canvas_item_set_modulate(body_.rid(),
			godot::Color(1.0f, 1.0f, 1.0f, static_cast<float>(alpha)));
}

void GubbinsPanelView::step_content_slide(double offset) {
	content_offset_ = static_cast<float>(offset);
	godot::RenderingServer::get_singleton()->canvas_item_set_transform(body_.rid(),
			godot::Transform2D(0.0f, godot::Vector2(0.0f, body_top() + content_offset_)));
}

void GubbinsPanelView::hover_tab(int32_t tab) {
	if (tab == hovered_tab_) {
		return;
	}
	const int32_t was = hovered_tab_;
	hovered_tab_ = tab;
	for (const int32_t changed : { was, tab }) {
		if (changed >= 0 && changed < static_cast<int32_t>(tab_titles_.size())) {
			tab_titles_[static_cast<std::size_t>(changed)].set_colour(title_colour(changed));
		}
	}
	draw_hover();
	const double to = tab >= 0 ? 1.0 : 0.0;
	const motion::Kind kind = tab >= 0 ? motion::Kind::HOVER_IN : motion::Kind::HOVER_OUT;
	const godot::Ref<godot::Tween> fade = motion::start(*this, hover_motion_, kind, motion::Channel::FADE);
	if (fade.is_valid()) {
		fade->tween_method(callable_mp(this, &GubbinsPanelView::step_hover), hover_alpha_, to,
				motion::seconds(kind, motion::Channel::FADE));
	} else {
		step_hover(to);
	}
}

void GubbinsPanelView::draw_hover() {
	// The hover fading out stays where it was; a new one is recorded under its tab.
	if (hovered_tab_ < 0 || hovered_tab_ >= static_cast<int32_t>(tab_rects_.size())) {
		return;
	}
	godot::RenderingServer::get_singleton()->canvas_item_clear(tab_hover_.rid());
	if (hover_box_.is_valid()) {
		const godot::Rect2 &cell = tab_rects_[static_cast<std::size_t>(hovered_tab_)];
		const float inset = scaled(HOVER_INSET);
		hover_box_->draw(tab_hover_.rid(), godot::Rect2(cell.position.x, cell.position.y + inset, cell.size.x,
												   std::max(0.0f, cell.size.y - inset * 2.0f)));
	}
}

void GubbinsPanelView::step_hover(double alpha) {
	hover_alpha_ = static_cast<float>(alpha);
	godot::RenderingServer::get_singleton()->canvas_item_set_modulate(tab_hover_.rid(),
			godot::Color(1.0f, 1.0f, 1.0f, hover_alpha_));
}

void GubbinsPanelView::settle_motion() {
	settle_tab_change();
	motion::finish(hover_motion_);
	if (hovered_tab_ >= 0 && hovered_tab_ < static_cast<int32_t>(tab_titles_.size())) {
		const int32_t was = hovered_tab_;
		hovered_tab_ = -1;
		tab_titles_[static_cast<std::size_t>(was)].set_colour(title_colour(was));
	}
	hovered_tab_ = -1;
	step_hover(0.0);
	GubbinsBoard::settle_motion();
}

bool GubbinsPanelView::own_motion_running() const {
	return running(indicator_motion_) || running(content_fade_) || running(content_slide_) || running(frame_motion_) ||
			running(hover_motion_);
}

void GubbinsPanelView::place_footer() {
	const float padding = this->padding();
	// The footer's item sits at its separator; its line under that.
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(footer_.rid());
	const godot::Rect2 separator(padding, 0.0f, std::max(0.0f, get_size().x - padding * 2.0f), rule());
	if (separator_box_.is_valid()) {
		separator_box_->draw(footer_.rid(), separator);
	}
	const float line = rule() + scaled(FOOTER_BELOW);
	fit_footer();
	footer_label_.move_to(godot::Vector2(padding, line + text_inset(label_style())));
	const float costs = line + (footer_stacked_ ? row_pitch() : 0.0f);
	footer_link_.move_to(godot::Vector2(padding, costs + row_pitch() + text_inset(label_style())));
	footer_worst_.move_to(godot::Vector2(padding, costs + text_inset(figure_style())));
	footer_mean_.move_to(godot::Vector2(padding, costs + text_inset(figure_style())));
	// A placement shows the whole footer at once: it redraws everything anyway.
	write_footer(FOOTER_WORST);
	write_footer(FOOTER_MEAN);
	footer_text_.flush();
}

void GubbinsPanelView::on_worked(int64_t now_usec, int64_t frame_usec) {
	if (footer_clock_.due(now_usec)) {
		footer_spread_.start(FOOTER_CELLS, now_usec, footer_clock_.interval());
		write_link();
		// What the tooltip of the keyboard tells can change with the frames and the pins.
		place_tip();
	}
	for (std::size_t count = footer_spread_.take(now_usec, frame_usec); count > 0; --count) {
		write_footer(footer_cursor_);
		footer_cursor_ = static_cast<FooterCell>((footer_cursor_ + 1) % FOOTER_CELLS);
	}
	footer_text_.flush();
}

void GubbinsPanelView::write_footer(FooterCell cell) {
	const float right = std::max(0.0f, get_size().x - padding() * 2.0f);
	// A quiet line: the costs in the muted colour, their units too.
	const godot::Color &shown = colour(ROLE_TEXT_MUTED);
	const bool wrote = cell == FOOTER_WORST
			? footer_worst_.show_value(static_cast<double>(get_self_time_worst_usec()) / 1000.0,
					  logic::ValueUnit::MILLISECONDS, 3, shown, shown, figure_style(), right)
			: footer_mean_.show_value(get_self_time_mean_usec() / 1000.0, logic::ValueUnit::MILLISECONDS, 3, shown,
					  shown, figure_style(), right - cost_width());
	if (wrote) {
		count_text_write();
	}
}

int64_t GubbinsPanelView::row_at(const godot::Vector2 &position) const {
	const godot::Vector2 in_body = position - godot::Vector2(0.0f, body_top());
	if (in_body.y < 0.0f || in_body.y >= body_height_) {
		return -1;
	}
	const std::vector<Row> &shown = rows();
	for (std::size_t index = 0; index < shown.size(); ++index) {
		if (shown[index].in_view && shown[index].rect.has_point(in_body)) {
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

bool GubbinsPanelView::_has_point(const godot::Vector2 &p_point) const {
	// Under its frame, the panel draws nothing and takes no click.
	const godot::Vector2 size = get_size();
	const float bottom = frame_bottom_ > 0.0f ? std::min(frame_bottom_, size.y) : size.y;
	return p_point.x >= 0.0f && p_point.y >= 0.0f && p_point.x < size.x && p_point.y < bottom;
}

void GubbinsPanelView::_gui_input(const godot::Ref<godot::InputEvent> &p_event) {
	const godot::Ref<godot::InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->is_pressed()) {
		const godot::Vector2 at = button->get_position();
		switch (button->get_button_index()) {
			case godot::MOUSE_BUTTON_LEFT: {
				const int32_t tab = tab_at(at);
				if (const std::optional<float> scroll = scroll_bar_.grab(at, scaled(SCROLL_BAR_REACH)); scroll.has_value()) {
					scroll_to(*scroll);
					accept_event();
				} else if (is_on_watches(at)) {
					end_watches();
					accept_event();
				} else if (tab >= 0) {
					set_current_tab(tab);
					accept_event();
				}
				break;
			}
			case godot::MOUSE_BUTTON_RIGHT: {
				const int64_t row = row_at(at);
				if (row >= 0 && is_stop(rows()[static_cast<std::size_t>(row)])) {
					toggle_pin(rows()[static_cast<std::size_t>(row)]);
					accept_event();
				}
				break;
			}
			case godot::MOUSE_BUTTON_WHEEL_UP:
			case godot::MOUSE_BUTTON_WHEEL_DOWN: {
				const float step = row_pitch() * SCROLL_LINES;
				scroll_to(scroll_ + (button->get_button_index() == godot::MOUSE_BUTTON_WHEEL_UP ? -step : step));
				accept_event();
				break;
			}
			default:
				break;
		}
		return;
	}
	if (button.is_valid()) {
		if (button->get_button_index() == godot::MOUSE_BUTTON_LEFT) {
			scroll_bar_.release();
		}
		return;
	}
	const godot::Ref<godot::InputEventMouseMotion> motion = p_event;
	if (motion.is_null()) {
		if (take_key(p_event)) {
			// A click gives a focus that the engine does not show. From the first key on, its ring and its tooltip do.
			if (has_focus() && !has_focus(true)) {
				grab_focus();
				show_cursor();
			}
			accept_event();
		}
		return;
	}
	if (scroll_bar_.is_held()) {
		scroll_to(scroll_bar_.drag(motion->get_position()));
		accept_event();
		return;
	}
	hover_tab(tab_at(motion->get_position()));
}

godot::String GubbinsPanelView::tooltip_at(const godot::Vector2 &position) const {
	if (footer_rect().has_point(position)) {
		return footer_about();
	}
	const int64_t row = row_at(position);
	if (row < 0) {
		return godot::String();
	}
	const Row &hovered = rows()[static_cast<std::size_t>(row)];
	const godot::Vector2 in_body = position - godot::Vector2(0.0f, body_top());
	if (hovered.kind() == FigureKind::TABLE) {
		// A text the table cuts short is told whole.
		const godot::String whole = hovered.table.cut_text(hovered.table.line_at(in_body.y));
		return whole.is_empty() ? hovered.figure->tooltip : whole;
	}
	const godot::String marked = mark_tooltip(hovered, in_body);
	if (!marked.is_empty()) {
		return marked;
	}
	return row_tooltip(hovered);
}

void GubbinsPanelView::toggle_pin(const Row &row) {
	const godot::Ref<GubbinsPins> pins = get_pins();
	pins->toggle(row.id);
	if (pins == GubbinsPins::get_shared()) {
		GubbinsPins::save_shared();
	}
}

void GubbinsPanelView::end_watches() {
	AgentLink::end_all();
	write_link();
}

void GubbinsPanelView::scroll_to(float scroll) {
	const float next = std::clamp(scroll, 0.0f, std::max(0.0f, content_height_ - body_height_));
	if (next != scroll_) {
		scroll_ = next;
		lay_out();
	}
}

bool GubbinsPanelView::take_key(const godot::Ref<godot::InputEvent> &event) {
	// The engine's own actions, so a game that changed their keys changes them here too.
	const auto pressed = [&event](const char *action) { return event->is_action_pressed(action, true, true); };
	if (pressed("ui_left") || pressed("ui_right")) {
		const int32_t tab = current_tab_ + (pressed("ui_left") ? -1 : 1);
		if (tab < 0 || tab >= get_tab_count()) {
			return false;
		}
		set_current_tab(tab);
		show_cursor();
		return true;
	}
	if (pressed("ui_down") || pressed("ui_up")) {
		return move_cursor(pressed("ui_down") ? 1 : -1);
	}
	if (pressed("ui_page_down") || pressed("ui_page_up")) {
		scroll_to(scroll_ + (pressed("ui_page_down") ? body_height_ : -body_height_));
		bring_cursor_into_view();
		return true;
	}
	if (pressed("ui_cancel")) {
		release_focus();
		return true;
	}
	if (!event->is_action_pressed("ui_accept", false, true) || cursor_ == ON_TABS) {
		return false;
	}
	if (cursor_ < static_cast<int64_t>(rows().size())) {
		const Row &row = rows()[static_cast<std::size_t>(cursor_)];
		if (row.in_view) {
			toggle_pin(row);
		} else {
			// The wheel moved the row away. It shows first, so nobody pins a row that they do not see.
			scroll_to_row(row);
		}
	} else if (AgentLink::held_count() > 0) {
		end_watches();
	}
	show_cursor();
	return true;
}

void GubbinsPanelView::scroll_to_row(const Row &row) {
	const float top = row.rect.position.y;
	const float below = row.rect.get_end().y - body_height_;
	scroll_to(scroll_ + (top < 0.0f ? top : std::max(0.0f, std::min(below, top))));
}

bool GubbinsPanelView::is_cursor_valid() const {
	const auto count = static_cast<int64_t>(rows().size());
	return cursor_ == ON_TABS || (cursor_ < count ? is_stop(rows()[static_cast<std::size_t>(cursor_)]) : cursor_ == count);
}

void GubbinsPanelView::bring_cursor_into_view() {
	const std::vector<Row> &shown = rows();
	if (cursor_ < 0 || cursor_ >= static_cast<int64_t>(shown.size()) || shown[static_cast<std::size_t>(cursor_)].in_view) {
		return;
	}
	const auto first = std::find_if(shown.begin(), shown.end(), [](const Row &row) { return row.in_view && is_stop(row); });
	if (first != shown.end()) {
		cursor_ = first - shown.begin();
		show_cursor();
	}
}

bool GubbinsPanelView::move_cursor(int64_t step) {
	const auto count = static_cast<int64_t>(rows().size());
	int64_t next = cursor_ + step;
	while (next >= 0 && next < count && !is_stop(rows()[static_cast<std::size_t>(next)])) {
		next += step;
	}
	if (next < ON_TABS || next > count) {
		return false;
	}
	cursor_ = next;
	if (next >= 0 && next < count) {
		scroll_to_row(rows()[static_cast<std::size_t>(next)]);
	}
	show_cursor();
	return true;
}

void GubbinsPanelView::show_cursor() {
	place_tip();
	const auto count = static_cast<int64_t>(rows().size());
	if (!is_active() || !has_focus() || cursor_ > count) {
		return;
	}
	if (cursor_ == ON_TABS) {
		godot::Ref<GubbinsLayoutTab> tab;
		if (get_tab_count() > 0) {
			tab = shown_layout_->get_tabs()[current_tab_];
		}
		set_accessibility_name(tab.is_valid() ? host()->translate(tab->get_title_key()) : godot::String());
		set_accessibility_description(godot::String());
	} else if (cursor_ == count) {
		set_accessibility_name(AgentLink::held_count() > 0 ? link_text_whole_ : footer_text_whole_);
		set_accessibility_description(footer_about());
	} else if (const Row &row = rows()[static_cast<std::size_t>(cursor_)]; is_stop(row)) {
		const godot::String value = told_value(row);
		set_accessibility_name(row.figure->label);
		set_accessibility_description(value.is_empty() ? row_tooltip(row) : value + godot::String("\n\n") + row_tooltip(row));
	}
}

void GubbinsPanelView::place_tip() {
	const auto count = static_cast<int64_t>(rows().size());
	if (!is_active() || !has_focus(true) || cursor_ > count) {
		tip_.hide();
		return;
	}
	const godot::Color &ring = colour(ROLE_ACCENT);
	if (cursor_ == ON_TABS) {
		const auto tab = static_cast<std::size_t>(current_tab_);
		tip_.show(tab < tab_rects_.size() ? tab_rects_[tab] : godot::Rect2(), godot::String(), ring, get_ui_scale());
		return;
	}
	if (cursor_ == count) {
		const float room = scaled(FOOTER_RING_ROOM);
		tip_.show(footer_rect().grow_individual(room, 0.0f, room, 0.0f), footer_about(), ring, get_ui_scale());
		return;
	}
	const Row &row = rows()[static_cast<std::size_t>(cursor_)];
	if (!row.in_view || !is_stop(row)) {
		tip_.hide();
		return;
	}
	godot::Rect2 target = row.rect;
	target.position.y += body_top();
	tip_.show(target, row_tooltip(row), ring, get_ui_scale());
}

godot::String GubbinsPanelView::row_tooltip(const Row &hovered) const {
	if (!hovered.figure.has_value()) {
		return godot::String();
	}
	// What its card cuts short is told whole, and the dot after a pinned row's label says what it means here.
	godot::String about;
	for (const FittedText *text : { &hovered.label_fit, &hovered.text }) {
		if (text->cut()) {
			about += text->whole + godot::String("\n\n");
		}
	}
	if (const godot::String cut = hovered.kind() == FigureKind::TABLE ? hovered.table.cut_texts() : godot::String(); !cut.is_empty()) {
		about += cut + godot::String("\n\n");
	}
	if (const godot::String cut = hovered.summary != nullptr ? hovered.summary->cut_texts() : godot::String(); !cut.is_empty()) {
		about += cut + godot::String("\n\n");
	}
	about += hovered.figure->tooltip;
	if (hovered.summary != nullptr && hovered.summary->has_wait()) {
		about += godot::String("\n\n") + host()->translate("The draw time includes the wait for the screen.");
	}
	if (const godot::String marks = hovered.kind() == FigureKind::GRAPH ? marks_text(hovered) : godot::String(); !marks.is_empty()) {
		about += godot::String("\n\n") + marks;
	}
	if (hovered.kind() == FigureKind::VALUE && hovered.budget > 0.0) {
		about += godot::String("\n\n") + host()->translate("Budget:") + godot::String(" ") + budget_text(hovered);
	}
	if (hovered.kind() != FigureKind::HEADING && get_pins()->has(hovered.id)) {
		return about + godot::String("\n\n") + host()->translate("Pinned to the overlay. To unpin it, right-click it or press Enter.");
	}
	return about;
}

godot::String GubbinsPanelView::_get_tooltip(const godot::Vector2 &p_at_position) const {
	return tooltip_at(p_at_position);
}

int64_t GubbinsPanelView::own_draw_item_count() const {
	// The tab bar, the hover, the indicator, the body and the footer, the footer's glyph layers, and any title or
	// footer text its batch cannot draw.
	auto count = static_cast<int64_t>(5 + footer_text_.item_count());
	for (const draw::TextCell &title : tab_titles_) {
		count += title.owns_item() ? 1 : 0;
	}
	for (const draw::TextCell *cell : { &footer_label_, &footer_link_, &footer_mean_, &footer_worst_ }) {
		count += cell->owns_item() ? 1 : 0;
	}
	return count;
}

godot::Vector2 GubbinsPanelView::_get_minimum_size() const {
	// The cards and the summary cut a text that is too long, so only the footer's costs ask for more.
	const float footer = padding() * 2.0f + costs_width();
	return godot::Vector2(std::max(scaled(MINIMUM_WIDTH), footer), scaled(MINIMUM_HEIGHT));
}

} // namespace gubbins
