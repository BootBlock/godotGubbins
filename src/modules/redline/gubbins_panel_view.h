#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/ref.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/text_cell.h"
#include "core/host_tooltip.h"
#include "core/logic/rate_clock.h"
#include "core/logic/refresh_spread.h"
#include "modules/redline/gubbins_board.h"
#include "modules/redline/gubbins_layout.h"
#include "modules/redline/gubbins_pins.h"

namespace gubbins {

/// Redline's full panel: a native `Control` a game puts in a window, scene or theme of its own. It shows one tab of
/// its layout at a time (a row of tab titles above, a scrolled body of rows, and a footer with the panel's own cost),
/// draws straight to the rendering server, and builds no tree of nodes. The body's text is one glyph batch, clipped
/// and scrolled with the body; the tab titles and the footer are another, outside the clip.
///
/// Click a tab title to show it; scroll the body with the wheel; right-click a row to pin it to the overlay or unpin
/// it. A row's tooltip says what the figure is, and a hitch's marker on a graph names the hitch's largest part and its
/// costliest scope, through the host's tooltip or Godot's own.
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

protected:
	godot::RID rows_parent() const override { return body_.rid(); }
	void place_rows() override;
	void on_activating() override;
	void on_built() override;
	void on_worked(int64_t now_usec, int64_t frame_usec) override;
	void on_active_changed(bool active) override;
	void on_pins_changed() override;
	int64_t own_draw_item_count() const override;

private:
	/// The footer's values, written in this order.
	enum FooterCell : std::uint8_t { FOOTER_WORST, FOOTER_MEAN, FOOTER_CELLS };

	void show_tab();
	void place_tabs();
	void place_footer();
	/// Shows the footer's `cell` (an unchanged value writes no text).
	void write_footer(FooterCell cell);
	void draw_markers();
	void on_layout_changed();
	/// The row under `position` (in the panel's coordinates), or -1.
	int64_t row_at(const godot::Vector2 &position) const;
	/// The tab title under `position`, or -1.
	int32_t tab_at(const godot::Vector2 &position) const;
	/// The height of a line of tab titles, the underline included.
	float tab_line_height() const;
	float body_top() const;
	float body_height() const;

	godot::Ref<GubbinsLayout> layout_;
	godot::Ref<GubbinsLayout> shown_layout_;
	int32_t current_tab_ = 0;
	bool show_background_ = true;

	draw::CanvasItem tab_bar_;
	draw::CanvasItem body_;
	draw::CanvasItem markers_;
	std::vector<draw::TextCell> tab_titles_;
	/// Each title's place, set by `place_tabs` and read by the hit test, and the lines the titles wrap to.
	std::vector<godot::Rect2> tab_rects_;
	int32_t tab_lines_ = 0;
	draw::TextCell footer_label_;
	draw::TextCell footer_mean_;
	draw::TextCell footer_worst_;
	logic::RateClock footer_clock_{ 1'000'000 };
	/// A due's footer values are spread over the frames to the next due, like the rows: one a frame
	/// while a frame is shorter than half the interval.
	logic::RefreshSpread footer_spread_;
	FooterCell footer_cursor_ = FOOTER_WORST;

	/// The tooltip `position` (in the panel's coordinates) shows: a marked hitch's, else its row's figure's; and the
	/// row and hitch it is for (-1 for none).
	godot::String tooltip_at(const godot::Vector2 &position, int64_t &row, int64_t &mark) const;

	/// Shows the tooltip of what is at `position`, unless it is the one shown.
	void hover(const godot::Vector2 &position);

	float scroll_ = 0.0f;
	float content_height_ = 0.0f;
	int64_t hovered_row_ = -1;
	/// The frame of the hitch whose marker the pointer is over, or -1.
	int64_t hovered_mark_ = -1;
	/// Where the pointer last was, and the tooltip shown there.
	godot::Vector2 hovered_at_;
	godot::String hovered_text_;
	HostTooltip tooltip_;
};

} // namespace gubbins
