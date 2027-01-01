#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/tween.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/glyph_batch.h"
#include "core/draw/text_cell.h"
#include "core/logic/card_flow.h"
#include "core/logic/rate_clock.h"
#include "core/logic/refresh_spread.h"
#include "modules/redline/gubbins_board.h"
#include "modules/redline/gubbins_layout.h"
#include "modules/redline/body_scroll_bar.h"
#include "modules/redline/gubbins_pins.h"
#include "modules/redline/keyboard_tip.h"

namespace gubbins {

/// Redline's full panel: a native `Control` a game puts in a window, scene or theme of its own. It shows one tab of
/// its layout at a time (a bar of tab titles above, a scrolled body of rows, and a footer with the panel's own cost),
/// draws straight to the rendering server, and builds no tree of nodes. The body's text is one glyph batch, clipped
/// and scrolled with the body; the tab titles are another, and the footer's a third, outside the clip.
///
/// Its frame ends under its footer, which follows the rows: a tab shorter than the panel leaves no empty space inside
/// the frame, and the space under it takes no click. A tab taller than the panel scrolls, the footer at the bottom.
///
/// The tab bar takes `tab_font` and `tab_height` from the theme of its type, and the tab hover and the separators from
/// the theme's `TabBar` and `HSeparator` styles, so it looks like every other tab bar of the theme. Changing the tab
/// slides the accent indicator under the new title and fades the new rows in, and the frame eases to the new height;
/// hovering a title fades its hover in and out. Each is a tween of a transform, a modulate or the frame, which stops
/// with its change.
///
/// The keyboard does all of it: left and right change the tab, up and down go from row to row (with the row's tooltip),
/// page up and page down scroll, `ui_accept` pins the row or ends the measurements of agents, and `ui_cancel` lets the
/// focus go.
///
/// Click a tab title to show it; scroll the body with the wheel or its bar; right-click a row to pin it to the overlay or unpin
/// it (a pinned row shows a dot after its label). A row's tooltip says what the figure is, and a hitch's marker on a
/// graph names the hitch's largest part and its costliest scope. While agents measure this game, the last line of the
/// footer says so, its tooltip says what, and a click on it ends that.
class GubbinsPanelView : public GubbinsBoard {
	GDCLASS(GubbinsPanelView, GubbinsBoard)

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	GubbinsPanelView();

	void _gui_input(const godot::Ref<godot::InputEvent> &p_event) override;
	godot::String _get_tooltip(const godot::Vector2 &p_at_position) const override;
	godot::Vector2 _get_minimum_size() const override;
	bool _has_point(const godot::Vector2 &p_point) const override;

	/// The layout it shows; null shows the shipped full layout.
	void set_layout(const godot::Ref<GubbinsLayout> &layout);
	godot::Ref<GubbinsLayout> get_layout() const { return layout_; }

	/// The tab shown, by index.
	void set_current_tab(int32_t tab);
	int32_t get_current_tab() const { return current_tab_; }
	int32_t get_tab_count() const;

	/// Whether it draws its own background (off when its host window draws one).
	void set_show_background(bool show);
	bool get_show_background() const { return show_background_; }

	/// A diagnostic: where the selected tab's indicator is drawn now, in the panel's coordinates (part way to its tab
	/// while it slides there).
	godot::Rect2 get_indicator_rect() const;

protected:
	godot::RID rows_parent() const override { return body_.rid(); }
	void place_rows() override;
	float default_padding() const override { return 16.0f; }
	bool wears_cards() const override { return true; }
	Rhythm default_rhythm() const override { return Rhythm{ 24.0f, 128.0f, 16.0f }; }
	void read_own_theme() override;
	bool marks_pins() const override { return true; }
	void settle_motion() override;
	bool own_motion_running() const override;
	void on_activating() override;
	void on_built() override;
	void on_worked(int64_t now_usec, int64_t frame_usec) override;
	void on_active_changed(bool active) override;
	int64_t own_draw_item_count() const override;

private:
	/// The footer's values, written in this order.
	enum FooterCell : std::uint8_t { FOOTER_WORST, FOOTER_MEAN, FOOTER_CELLS };

	void show_tab();
	void place_tabs();
	/// Lays the footer's text out across the panel's width (its place down the panel is its item's transform).
	void place_footer();
	/// Writes the line of the link, where its text changed.
	void write_link();
	/// Whether `position` is on that line while agents measure this game.
	bool is_on_watches(const godot::Vector2 &position) const;
	/// Shows the footer's `cell` (an unchanged value writes no text).
	void write_footer(FooterCell cell);
	void on_layout_changed();
	/// The row under `position` (in the panel's coordinates), or -1.
	int64_t row_at(const godot::Vector2 &position) const;
	/// Whether `row` is a figure, which the keyboard stops at and which can be pinned.
	static bool is_stop(const Row &row) { return row.figure.has_value() && row.kind() != FigureKind::HEADING; }
	/// What the tooltip of `row` says.
	godot::String row_tooltip(const Row &row) const;
	void toggle_pin(const Row &row);
	void end_watches();
	/// Scrolls the body to `scroll`, as far as the content goes.
	void scroll_to(float scroll);
	/// Scrolls as little as shows the whole of `row`.
	void scroll_to_row(const Row &row);
	/// The place of the line of the watches in the footer.
	godot::Rect2 watches_rect() const;
	/// The place of the footer's lines.
	godot::Rect2 footer_rect() const;
	/// The footer's texts that are cut, whole, and what the agents watch. Empty where there is neither.
	godot::String footer_about() const;
	/// Whether the keyboard stops at the footer: it has more to tell there, or something to end.
	bool is_footer_stop() const;

	/// Does what a key asks for. Whether it was one of the panel's.
	bool take_key(const godot::Ref<godot::InputEvent> &event);
	/// Moves the keyboard by one stop in the direction `step` (1 or -1). False at the end, so the focus can leave.
	bool move_cursor(int64_t step);
	/// Draws the ring and the tooltip where the keyboard is, and tells a screen reader what is there.
	void show_cursor();
	/// The ring and the tooltip alone, or none without a focus that shows.
	void place_tip();
	/// Whether the rows, as they are now, have a stop where the keyboard is.
	bool is_cursor_valid() const;
	/// Moves the keyboard to the first stop in view, where a scroll left it on a row that is out of view.
	void bring_cursor_into_view();
	/// The tab title under `position`, or -1.
	int32_t tab_at(const godot::Vector2 &position) const;
	float body_top() const;
	/// The footer's height: its separator, the space under it, and its lines.
	float footer_height() const;
	/// The thickness of a separator at the panel's scale.
	float rule() const;
	/// The colour of tab `tab`'s title: `text` when it is selected or hovered, else `text_muted`.
	const godot::Color &title_colour(int32_t tab) const;

	/// Moves the hover to tab `tab` (-1 for none): its title brightens, and its hover fades in (or the hover fades out).
	void hover_tab(int32_t tab);
	/// Records the hover's fill under the hovered tab.
	void draw_hover();
	/// Where the indicator sits under tab `tab`: the title's width, at the bottom of its cell.
	godot::Rect2 indicator_under(int32_t tab) const;
	/// Records the indicator at the width of its target, and places it where it is now.
	void draw_indicator();
	/// Slides the indicator from where it was and fades the new tab's rows in, unless the change came too soon after
	/// the last one (a title clicked again and again), when both land at once.
	void play_tab_change(const godot::Rect2 &from);
	/// Drops the tab change's motion at its end state at once.
	void settle_tab_change();
	/// Moves the frame's bottom (and the footer with it) to `bottom`: eased while a tab change runs, else at once.
	void move_frame(float bottom);
	/// Shows the footer's label and its link line, each cut to its room.
	void fit_footer();
	/// The width of one of the footer's costs, with the space before it.
	float cost_width() const;
	/// The room that both costs take beside the label.
	float costs_width() const;

	// The eased changes' steps, each one call to the rendering server (the frame's two: its background and the footer).
	void step_indicator(double progress);
	void step_hover(double alpha);
	void step_content_fade(double alpha);
	void step_content_slide(double offset);
	void step_frame(double bottom);

	godot::Ref<GubbinsLayout> layout_;
	godot::Ref<GubbinsLayout> shown_layout_;
	int32_t current_tab_ = 0;
	bool show_background_ = true;

	/// What it takes from the theme: the titles' style, a tab's height and the inset of its title, the hover's fill, the
	/// separator, and the indicator (made in the accent colour).
	draw::TextStyle tab_style_;
	float tab_height_ = 0.0f;
	float tab_inset_ = 0.0f;
	godot::Ref<godot::StyleBox> hover_box_;
	godot::Ref<godot::StyleBox> separator_box_;
	godot::Ref<godot::StyleBoxFlat> indicator_box_;

	/// The separators, the hover's fill (under the titles), the indicator, the body and the footer.
	draw::CanvasItem tab_bar_;
	draw::CanvasItem tab_hover_;
	draw::CanvasItem indicator_;
	draw::CanvasItem body_;
	draw::CanvasItem footer_;
	/// The footer's text, moving with its item; made before the cells that write into it, so it outlives them.
	draw::GlyphBatch footer_text_;
	std::vector<draw::TextCell> tab_titles_;
	/// Each tab's cell (its title with its inset each side), set by `place_tabs` and read by the hit test, and the lines
	/// the titles wrap to.
	std::vector<godot::Rect2> tab_rects_;
	int32_t tab_lines_ = 0;
	draw::TextCell footer_label_;
	/// The footer's two texts whole, before they are cut to the panel's width.
	godot::String footer_text_whole_;
	bool footer_label_cut_ = false;
	bool footer_link_cut_ = false;
	/// Whether the costs stand under the label.
	bool footer_stacked_ = false;
	godot::String link_text_whole_;
	/// Where each row goes, kept between two lay outs so that none allocates.
	std::vector<logic::CardBlock> blocks_;
	/// The sign of an open link for agents, on a line of its own under the costs. Empty without one.
	draw::TextCell footer_link_;
	/// How many measurements of agents that line tells, or -1 before its first text.
	std::int64_t shown_watches_ = -1;
	bool shows_change_ = false;
	draw::TextCell footer_mean_;
	draw::TextCell footer_worst_;
	logic::RateClock footer_clock_{ 1'000'000 };
	/// A due's footer values are spread over the frames to the next due, like the rows: one a frame
	/// while a frame is shorter than half the interval.
	logic::RefreshSpread footer_spread_;
	FooterCell footer_cursor_ = FOOTER_WORST;

	/// The tooltip `position` (in the panel's coordinates) shows: a marked hitch's, else its row's figure's (and whether
	/// it is pinned).
	godot::String tooltip_at(const godot::Vector2 &position) const;

	/// Where the keyboard is: a row's index, the count of the rows for the footer, or ON_TABS.
	static constexpr int64_t ON_TABS = -1;
	int64_t cursor_ = ON_TABS;
	KeyboardTip tip_;
	BodyScrollBar scroll_bar_;
	float scroll_ = 0.0f;
	float content_height_ = 0.0f;
	float body_height_ = 0.0f;
	/// The tab title the pointer is over, or -1.
	int32_t hovered_tab_ = -1;

	/// The motion of a tab change: the indicator's slide (from `indicator_from_` to its tab's place, `progress` of the
	/// way), the new rows' fade and rise, and the frame's height (`frame_bottom_` drawn now, easing to
	/// `frame_target_`); and the hover's fade.
	godot::Rect2 indicator_from_;
	godot::Rect2 indicator_to_;
	float indicator_progress_ = 1.0f;
	/// Set when the indicator's look changed (a new accent or scale), so it is recorded again.
	bool indicator_restyled_ = true;
	float hover_alpha_ = 0.0f;
	float content_offset_ = 0.0f;
	float frame_bottom_ = 0.0f;
	float frame_target_ = 0.0f;
	/// Set while a tab change that eases lays the panel out, so the frame eases to its new height.
	bool easing_tab_ = false;
	int64_t last_tab_usec_ = 0;
	godot::Ref<godot::Tween> indicator_motion_;
	godot::Ref<godot::Tween> content_fade_;
	godot::Ref<godot::Tween> content_slide_;
	godot::Ref<godot::Tween> frame_motion_;
	godot::Ref<godot::Tween> hover_motion_;
};

} // namespace gubbins
