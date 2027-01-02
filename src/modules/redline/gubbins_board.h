#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/glyph_batch.h"
#include "core/draw/graph_strip.h"
#include "core/draw/shaped_texts.h"
#include "core/draw/text_cell.h"
#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/gubbins_host.h"
#include "core/gubbins_probes.h"
#include "core/hitch_marks.h"
#include "core/logic/bands.h"
#include "core/logic/pace.h"
#include "core/logic/rate_clock.h"
#include "core/logic/refresh_spread.h"
#include "core/logic/self_time.h"
#include "core/palettes.h"
#include "core/ui_theme_slot.h"
#include "modules/redline/bar_layer.h"
#include "modules/redline/board_graph.h"
#include "modules/redline/budget_meter.h"
#include "modules/redline/frame_summary.h"
#include "modules/redline/graph_head.h"
#include "modules/redline/gubbins_pins.h"
#include "modules/redline/row_dress.h"
#include "modules/redline/table_cells.h"

namespace gubbins {

/// What the panel and the overlay share: a list of figures shown as rows (the summary of the frame, a value, a graph, a
/// heading or a text such as "Bound by"), each on one line or in a card (`RowDress`), read at each figure's own rate while the board is shown, and nothing at all while it is not. Its text is drawn in glyph batches
/// (`draw::GlyphBatch`, a canvas item a glyph texture however many rows there are) and its graphs in an item each
/// sharing one material (`draw::GraphMaterial`), so the engine draws a board in a few batches whatever its rows.
///
/// While it is shown it holds the hitch recorder (where Capture runs and `gubbins/capture/hitches` is on) and marks each
/// hitch it keeps on its graphs, at the hitch's frame.
///
/// Its type sets in the theme: labels in `font`, section headings in `heading_font` at `heading_font_size`, figures in
/// `figure_font` (tabular figures; their units in `font`), a graph's scale in `font` with tabular figures at
/// `small_font_size`, the figure of a card in `figure_font` at `card_figure_size`, the time of the frame in `display_font`
/// at `display_font_size`, the constants `row_pitch`, `graph_height`, `section_gap` and `card_gap`, and its frame, the
/// `panel` style box. A theme without one of them leaves the board its own (`default_rhythm`, and `font` with tabular figures for
/// figures).
///
/// It moves only when something changes, each change eased out (`motion`) by a tween of the board's that ends with the
/// change: shown, it fades in and slides in from its edge; a graph whose scale changes eases to its new top. A tween's
/// step sets one thing on the rendering server (an item's modulate or transform, a graph's instance parameter) and
/// rebuilds nothing. Hidden, it drops every tween at its end state at once: a board that went on drawing a fade after
/// it was hidden would have to keep working while hidden.
///
/// While it is hidden, out of the tree, or its module is off, a board processes nothing, holds no probe and no
/// sampler, polls no source and listens to no host: its only cost is its existence. Shown, each frame costs a clock
/// comparison a rate; a due rate reads only its rows in view, a row writes its glyphs or graph only when what it
/// shows changed, and the batches send their quads at the end of the frame only when one changed. The board times its
/// own work (`get_self_time_mean_usec`, over the last 10 seconds) in the processor time of its thread, so what other
/// programs take from that thread is not counted.
class GubbinsBoard : public godot::Control {
	GDCLASS(GubbinsBoard, godot::Control)

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	/// The module whose switch turns every board off.
	static constexpr const char *MODULE = "redline";

	GubbinsBoard();
	~GubbinsBoard() override;

	void _process(double p_delta) override;
	/// Does a frame's work at `now_usec` (a `Time.get_ticks_usec` reading) for a frame that lasted `frame_usec`:
	/// `_process` calls it, and a test calls it with times it chooses. Nothing while the board is not shown.
	void work_at(int64_t now_usec, int64_t frame_usec);

	/// Whether it is shown and working.
	bool is_active() const { return active_; }

	/// Its own processor time a frame, in microseconds: the mean and the worst of the last 10 seconds.
	double get_self_time_mean_usec() const;
	int64_t get_self_time_worst_usec() const;
	/// Native: both of one moment, NAN with no frame measured.
	logic::SelfTime::Costs self_costs() const;
	/// Its own processor time in the last frame it worked, in microseconds, for a harness that times every frame.
	int64_t get_last_self_time_usec() const { return last_self_usec_; }
	/// The texts it has written since it was made: none while the values it shows hold still.
	int64_t get_text_writes() const { return text_writes_; }
	/// The rows it shows.
	int64_t get_row_count() const { return static_cast<int64_t>(rows_.size()); }
	/// A diagnostic: the canvas items it draws with now (its background, its glyph batches' layers, an item for each
	/// piece of text a batch cannot draw, one a graph, and a subclass's own). Text that batches adds none.
	int64_t get_draw_item_count() const;
	/// A diagnostic: for each graph in view, how many of its newest samples it holds back and how far it has scrolled
	/// into them since its last draw, as pairs (lag, scroll).
	godot::PackedInt32Array get_graph_scrolls() const;
	/// A diagnostic: whether one of its eased changes is running (none runs while it is still).
	bool is_moving() const;
	/// A diagnostic: the colour the value of row `row` is drawn in (its number's), or a clear colour for a row with none.
	godot::Color get_value_colour(int64_t row) const;
	/// A diagnostic: each word of row `row` that names a curve or a part of a bar, whole, and the colour that it is drawn in.
	godot::Dictionary get_curve_words(int64_t row) const;
	/// A diagnostic: the colours that the graphs draw their curves in, from the bottom, and then that of their budget line.
	godot::PackedColorArray get_curve_colours() const;

	/// The size of its text and spacing, as a share of the theme's.
	void set_ui_scale(float scale);
	float get_ui_scale() const { return ui_scale_; }

	/// The probes it holds the sampler and the render time through: the game's shared set unless a test gives its own.
	void set_probes(const godot::Ref<GubbinsProbes> &probes);
	godot::Ref<GubbinsProbes> get_probes() const { return hold_.probes(); }

	/// The figures pinned to the overlay: the game's shared set (`GubbinsPins.get_shared`) unless one is given.
	void set_pins(const godot::Ref<GubbinsPins> &pins);
	godot::Ref<GubbinsPins> get_pins() const;


protected:
	/// The draw order of the items under a parent, above the background (-1) and the text (0, the default).
	static constexpr std::int32_t DRAW_CARDS = -1;
	static constexpr std::int32_t DRAW_BARS = 1;
	static constexpr std::int32_t DRAW_GRAPHS = 1;
	static constexpr std::int32_t DRAW_MARKERS = 2;

	/// How a board spaces its rows, in its units before its scale: the theme's constants of its type, else these.
	struct Rhythm {
		/// The height of a row of text.
		float row_pitch;
		/// The height of a graph, under its label's row.
		float graph_height;
		/// The space above a section's heading (none above the first).
		float section_gap;
	};

	/// A text, and as much of it as its room shows, measured again only when one of the two changes.
	struct FittedText {
		godot::String whole;
		godot::String fitted;
		float room = -1.0f;

		/// Whether the last fit cut the text.
		bool cut() const { return fitted != whole; }
		const godot::String &fit(draw::ShapedTexts &texts, const godot::String &text, const draw::TextStyle &style, float width);
	};

	/// What stands under the bar of a figure with a budget.
	enum class LimitNote : std::uint8_t {
		BUDGET, ///< The budget.
		AT_CAP, ///< The frame waits for a cap, which is no cost of the game.
		WITH_WAIT, ///< Nobody can tell how much of the time is the wait for a cap.
	};

	/// One figure the board shows.
	struct Row {
		godot::String id;
		/// The figure, or nothing for an id no one knows (shown as such).
		std::optional<Figure> figure;
		/// The feed of its family, for a family's figure (the board's `FigureHold` owns it), else null.
		FigureFeed *feed = nullptr;
		draw::TextCell label;
		draw::TextCell value;
		BoardGraph graph;
		TableCells table;
		/// The summary of the frame, for its row.
		std::unique_ptr<FrameSummary> summary;
		/// The label whole, and as it fits its room, and the text of a text row.
		godot::String whole_label;
		float whole_label_width = 0.0f;
		FittedText label_fit;
		FittedText text;
		/// The widest text that a text row has told since the rows were built, so its card does not change its form back and forth.
		float widest_text = 0.0f;
		/// What stands beside the name of a graph.
		GraphHead head;
		/// The bar of a figure with a budget, and the budget under it.
		BudgetMeter meter;
		draw::TextCell limit;
		LimitNote limit_note = LimitNote::BUDGET;
		/// How its card holds it, chosen by the board's subclass as it lays out.
		CardForm form = CardForm::STACKED;
		/// The tween that eases a graph's axis to its new top.
		godot::Ref<godot::Tween> top_motion;
		/// For a value that is one part of a graph of several series in its section (a part of a stacked frame): the
		/// series' index, whose colour its swatch and its label show as the graph's legend; -1 for none.
		std::int32_t swatch = -1;
		/// The figure's budget at the tier in force, read when the board is built or its host changes.
		double budget = 0.0;
		/// Whether that budget is the whole frame's, which a cap's wait is no cost against.
		bool judges_frame = false;
		/// Where it sits in its parent item, laid out by the board's subclass.
		godot::Rect2 rect;
		/// Whether its table waits for its texts to be shaped.
		bool awaits_texts = false;
		/// Whether it is in view: a row out of view reads and records nothing.
		bool in_view = true;

		FigureKind kind() const { return figure.has_value() ? figure->kind : FigureKind::VALUE; }
	};

	/// Shows the figures `ids`, in order; built at once when the board is active, else when it next is. An id whose
	/// module does not run (`figure_missing_module`) is left out quietly; an id no one knows is shown as such.
	void set_items(const godot::PackedStringArray &ids);
	const godot::PackedStringArray &items() const { return items_; }

	/// The item every item the board draws with is made under: it fades and slides the whole board as it opens.
	const godot::RID &content_item() const { return content_.rid(); }
	/// The item its background is drawn in, under every other: what a subclass draws under its text goes in an item
	/// made under it (the engine draws an item's children after it, and before its later siblings).
	const godot::RID &background_item() const { return background_.rid(); }
	/// The item the rows are made under; a board that scrolls or clips gives its own (under `content_item`).
	virtual godot::RID rows_parent() const { return content_.rid(); }
	/// Lays out the rows (sets each one's `rect` and `in_view`, and moves its cells); called by `lay_out`.
	virtual void place_rows() = 0;
	/// Lays the board out (`place_rows`) and sends the text it moved: after a build, a resize, a restyle or a scroll.
	void lay_out();
	/// The canvas items a subclass draws with of its own, for `get_draw_item_count`.
	virtual int64_t own_draw_item_count() const { return 0; }
	/// The space inside its edge when the theme gives its type no `panel` style box.
	virtual float default_padding() const = 0;
	/// The spacing of its rows when the theme gives its type none.
	virtual Rhythm default_rhythm() const = 0;
	/// Reads what a subclass takes from the theme of its own, after the board read its own (and the host's colours).
	virtual void read_own_theme() {}
	/// The side it slides in from as it opens: 1 from the right, -1 from the left.
	virtual float open_from() const { return 1.0f; }
	/// Whether its figures stand in cards, or each on one line.
	virtual bool wears_cards() const { return false; }
	/// Whether it marks the rows pinned to the overlay (a board that shows only pinned rows has no need).
	virtual bool marks_pins() const { return false; }
	/// Drops every eased change of the board at its end state at once: when it stops working, and before what it eases
	/// is built again. A subclass that eases its own changes adds them, and calls this.
	virtual void settle_motion();
	/// Whether a subclass's own eased change runs, for `is_moving`.
	virtual bool own_motion_running() const { return false; }
	/// Whether `held` holds a tween that is running.
	static bool running(const godot::Ref<godot::Tween> &held);
	/// Whether a change repeated within `RETRIGGER_USEC` of the last (`last_usec`, which it moves on to now) is one a
	/// user repeats so fast (a held key, a toggle hit twice) that it skips its motion.
	static bool retriggered(std::int64_t &last_usec);
	/// The time within which a repeated change skips its motion.
	static constexpr std::int64_t RETRIGGER_USEC = 150'000;
	/// The space between its edge and what it draws, at its UI scale: the left content margin of its type's `panel`
	/// style box in the theme (one margin for every side), else `default_padding`.
	float padding() const { return scaled(padding_); }
	/// Scrolls each graph on by the samples taken since it was drawn: one parameter of the graphs' shared material.
	void scroll_graphs();
	/// Just before the board starts working: a subclass sets its items (`set_items`), so the first build is the only one.
	virtual void on_activating() {}
	/// After the rows are built: a subclass makes its own items.
	virtual void on_built() {}
	/// Each frame the board works, after the due rows, with the frame time: a subclass refreshes its own items (its
	/// footer, say).
	virtual void on_worked(int64_t /*now_usec*/, int64_t /*frame_usec*/) {}
	/// When the board starts or stops working.
	virtual void on_active_changed(bool /*active*/) {}
	/// When the pins change while the board works (and once when it is given new pins while it works).
	virtual void on_pins_changed() {}

	/// Moves a row's cells to their places in its `rect` (`RowDress`) and shows or hides it; a row in view is read at once.
	void place_row(Row &row, bool in_view);
	/// Reads and shows `row` now.
	void refresh(Row &row);
	/// Rebuilds the rows from `items()` now (when active).
	void rebuild();

	/// The board's text styles: labels, section headings, and figures.
	const draw::TextStyle &label_style() const { return label_style_; }
	const draw::TextStyle &figure_style() const { return figure_style_; }
	const godot::Color &colour(PaletteRole role) const { return colours_[role]; }
	float scaled(float units) const { return units * ui_scale_; }
	/// A font size of the theme at the board's scale.
	std::int32_t scaled_size(std::int32_t size) const;
	/// The suite's theme, which the board reads itself, so that no look of the game reaches it.
	godot::Ref<godot::Theme> suite_theme() const;
	/// The type of the board, its own or `GubbinsBoard`, for which the theme has the item `name`, or none.
	godot::StringName type_with(godot::Theme::DataType data, const godot::StringName &name) const;
	/// The theme's style box `name` of `type`, or null.
	godot::Ref<godot::StyleBox> box_or_none(const godot::StringName &name, const godot::StringName &type) const;
	/// The theme's font `name` for the board's type, or `fallback` where the theme has none.
	godot::Ref<godot::Font> font_or(const godot::StringName &name, const godot::Ref<godot::Font> &fallback) const;
	/// The theme's constant `name` for the board's type at its scale, or `fallback` (in units) where the theme has none.
	float constant_or(const godot::StringName &name, float fallback) const;
	/// The theme's font size `name` for the board's type, or `fallback` where the theme has none.
	std::int32_t font_size_or(const godot::StringName &name, std::int32_t fallback) const;
	/// The height of a row of text, at the board's scale.
	float row_pitch() const { return row_pitch_; }
	/// From the top of a row to the top of its text, so a line of `style` sits centred in the row.
	float text_inset(const draw::TextStyle &style) const;
	/// The budget of `row` as a card and a tooltip tell it. Only for a row with one.
	godot::String budget_text(const Row &row) const { return budget_text(*row.figure, row.budget); }
	godot::String budget_text(const Figure &figure, double budget) const;
	/// Writes the limit of a figure with a budget, at the right edge under its bar.
	void show_limit(Row &row);
	/// Shows what stands beside the name of the graph `row`.
	void show_head(Row &row);
	/// From which frame time on a frame gets a mark on a graph now, as a tooltip tells it. Empty while none can.
	godot::String marks_text(const Row &row) const;
	/// What the row shows now, in words for a screen reader: its figure, its text, or the state of the frame.
	godot::String told_value(const Row &row) const;
	/// The space above `row`: a section's gap above a heading, unless it is the `first` row.
	float space_above(const Row &row, bool first) const;
	/// The height `row` takes: a row's pitch, and as many as a table has lines; a heading's line and the space under it;
	/// or a label's row, its graph and the space under that.
	float row_height(const Row &row) const;
	/// Draws the board's background over `size`, or none when not `shown`.
	void draw_background(const godot::Vector2 &size, bool shown);
	/// Sizes the board to `size` from its own layout (a board that fits its rows), without laying it out again for the
	/// resize that causes.
	void resize_to(const godot::Vector2 &size);
	/// The least width of a card that shows `row` whole: its label with its marks.
	float card_width(const Row &row) const;
	/// The least width of a card that shows `row` on one line, or 0 for a row that has no such form.
	float line_card_width(const Row &row) const;
	/// The height of a card on one line.
	float line_card_height() const { return dress_.line_height(); }
	/// The space between two cards, and under a card.
	float card_gap() const { return dress_.card_gap; }
	/// The room that a pin's mark takes after a label.
	float pin_room() const;
	/// The widest label of the rows built, with its swatch.
	float widest_label() const;
	/// The width of the widest name of a graph with the names of its curves, 0 for no graph.
	float widest_head();
	/// The width a value takes at most, in the board's style.
	float value_width() const { return value_width_; }
	/// The width the value column needs: a value's, the least a table takes, or the widest text a text row has shown
	/// (which only grows, so a verdict that changes never makes the board jump back and forth).
	float column_width() const { return std::max(value_width_, widest_text_); }
	std::vector<Row> &rows() { return rows_; }
	const std::vector<Row> &rows() const { return rows_; }
	const godot::Ref<GubbinsHost> &host() const { return host_; }
	/// Counts the texts a subclass shaped of its own.
	void count_text_write() { count_text_writes(1); }
	void count_text_writes(std::int64_t count) { text_writes_ += count; }
	/// Draws the rows' swatches and, where the board marks them, the pins: after a lay out, and when the pins change.
	void draw_row_marks();
	/// Shapes the labels of the figures `ids` while the board works, a few in each frame, so that a board that shows them later
	/// shapes none of them. Does nothing where it has done so for the same ids already.
	void prepare_items(const godot::PackedStringArray &ids);
	/// The glyph batch for a subclass's own text, under the board's own item (unclipped, unscrolled).
	draw::GlyphBatch &own_text() { return own_text_; }
	/// The texts that the board shaped, for a subclass's own text too.
	draw::ShapedTexts &texts() { return texts_; }
	/// The tooltip of the hitch marked on `row`'s graph at `position` (in the rows' parent's coordinates), within a few
	/// pixels; empty where none is marked there.
	godot::String mark_tooltip(const Row &row, const godot::Vector2 &position) const;

private:
	/// The time of a frame that the texts of later rows may take. One text can take a little longer.
	static constexpr std::int64_t PREPARE_USEC = 50;

	/// A rate the board reads at, and the rows and sources read at it.
	/// Rows that share a refresh interval. Each due starts a pass over the rows in view, spread over the frames to the
	/// next due from where the last pass stopped, so no frame refreshes them all and none is left behind.
	struct RateGroup {
		logic::RateClock clock{ 0 };
		std::vector<std::uint32_t> rows;
		std::vector<godot::Ref<GubbinsSource>> sources;
		/// The feeds a due of the group samples: those of its rows' families.
		std::vector<FigureFeed *> feeds;
		logic::RefreshSpread spread;
		std::size_t cursor = 0;
	};
	/// A text that the board prepares, and the style it will stand in.
	struct PendingText {
		godot::String text;
		const draw::TextStyle *style = nullptr;
	};
	/// Lists the texts of the row that the figure `id` will have, as far as they are known before it is read.
	void list_texts(const godot::String &id);
	/// Shapes the next texts of `prepare_items`, and those of the tables that wait for theirs, for about `PREPARE_USEC` each.
	void prepare_texts();
	/// Whether `figure` shows its share of `budget` as a bar with the budget under it.
	bool has_meter(const Figure &figure, double budget) const;

	/// Refreshes the next `count` rows in view of `group`, from its cursor on.
	void refresh_next(RateGroup &group, std::size_t count, const FigureContext &reading);

	void update_activity(bool leaving = false);
	void build();
	void read_host();
	/// Reads the theme's fonts, sizes, constants and frame for the board's type, at its scale: at the first build, and
	/// after its theme, its host or its scale changed (so a build for new rows alone shapes nothing again).
	void read_theme();
	/// Reads what the cards and the summary of the frame take from it: labels in `labels` and figures in `figures`.
	void read_cards(const godot::Ref<godot::Font> &labels, const godot::Ref<godot::Font> &figures);
	/// The style of a row's label as the board dresses it.
	const draw::TextStyle &row_label_style() const;
	/// `font` with tabular figures, made once a font: the figure font for a theme that gives none, and the font of a
	/// graph's scale.
	godot::Ref<godot::Font> tabular(const godot::Ref<godot::Font> &font);
	/// Gives each value that is a part of a graph of several series in its section that series' swatch and colour.
	void assign_swatches();
	/// Holds what the rows read (`FigureHold`), the render time measured on the board's own viewport.
	void hold_figures();
	void on_host_changed();
	/// The font was changed or its glyph cache was cleared, so every glyph that the board drew or kept is stale.
	void on_font_changed();
	void relay_pins_changed();
	void refresh_value(Row &row, const FigureContext &context);
	/// Shows `value` of `row` as its dress places it, and its share of its budget in its meter.
	bool show_row_value(Row &row, double value, const godot::Color &shown, logic::Band band);
	/// The room for the widest usual value of `row` in a card on one line.
	float value_room(const Row &row) const;
	/// Where the parts of `row` go in its rect.
	RowDress::Places places_of(const Row &row) const;
	/// Shows the label of `row`, cut to `room`.
	void show_label(Row &row, float room);
	/// Draws the card under each row that has one: after a lay out.
	void draw_cards();
	/// How the summary of the frame is worn now.
	FrameSummary::Wear summary_wear() const;
	/// Shows a text row's text (a family's verdict, such as "Bound by"), right-aligned in its row.
	void refresh_text(Row &row);
	/// How what stands beside the name of a graph is worn now.
	GraphHead::Wear head_wear() const { return { row_label_style(), colours_, dress_.part_gap }; }
	/// How the graphs' labels are worn now.
	BoardGraph::Wear graph_wear() const;
	/// The colour a value in `band` is drawn in: `text`, unless it is past its budget's warning share (`warning`) or its
	/// budget (`bad`). A value within its budget is no news, so it takes no colour of its own.
	const godot::Color &band_colour(logic::Band band) const;
	void refresh_graph(Row &row);
	/// Shows a table row's table, as its family's feed keeps it.
	void refresh_table(Row &row);
	/// Eases `row`'s graph to its axis's new top, or sets it at once where it has none yet or motion is off.
	void ease_top(Row &row);
	/// Draws `row`'s graph at the axis top `top` and moves its guides' labels to their lines.
	void show_top(Row &row, float top);
	/// A step of a graph's top easing: `top`, for the row at `index`.
	void step_top(double top, int64_t index);
	/// Fades in and slides the board in from its edge as it starts working, unless it was shown or hidden a moment
	/// ago, or opens in a window of its own (which the system animates).
	void play_open();
	/// The open's steps: the content's alpha, and its offset from its place.
	void step_open_fade(double alpha);
	void step_open_slide(double offset);
	/// Holds the hitch recorder while the board works, or lets it go.
	void hold_hitches(bool held);
	/// Sends the text written since the last flush.
	void flush_text();

	godot::PackedStringArray items_;
	// The batches and the graph material outlive the rows (and a subclass's cells) that write into them.
	/// Under the board's own item, and over every other item the board makes.
	draw::CanvasItem content_;
	/// The shaped texts of every row that the board showed of late, and of those that it prepared.
	draw::ShapedTexts texts_;
	draw::GlyphBatch rows_text_;
	draw::GlyphBatch own_text_;
	draw::GraphMaterial graphs_;
	BarLayer bars_;
	std::vector<Row> rows_;
	std::vector<RateGroup> groups_;

	/// The figures whose labels the board prepares, the next of them, and the style and the catalogue that it prepared them for.
	godot::PackedStringArray prepared_ids_;
	std::int64_t next_prepared_ = 0;
	std::uint64_t prepared_style_ = 0;
	std::int64_t prepared_catalogue_ = -1;
	std::vector<PendingText> pending_texts_;
	/// Whether the table of some row waits for its texts.
	bool tables_wait_ = false;

	godot::Ref<GubbinsHost> host_;
	mutable godot::Ref<GubbinsPins> pins_;
	/// Under every other item the board makes.
	draw::CanvasItem background_;
	/// The rows' swatches and pin marks, over the rows' text.
	draw::CanvasItem row_marks_;
	/// The surfaces of the cards, under the rows' text.
	draw::CanvasItem cards_;
	/// What its rows read, held while it works.
	FigureHold hold_;
	/// The hitch recorder, while the board works and the project lets it hold one (else null).
	HitchMarks *hitches_ = nullptr;
	std::int64_t catalogue_revision_ = -1;
	/// The pace the values are judged at.
	logic::Pace pace_;
	/// The rows that are graphs, which scroll each frame.
	std::vector<std::uint32_t> graph_rows_;

	draw::TextStyle label_style_;
	draw::TextStyle heading_style_;
	draw::TextStyle figure_style_;
	/// A graph's guide labels: the labels' font at the small size, with tabular figures.
	draw::TextStyle scale_style_;
	/// The label and the figure of a card.
	draw::TextStyle caption_style_;
	draw::TextStyle card_figure_style_;
	/// The time of the frame, its unit, and its state.
	draw::TextStyle display_style_;
	draw::TextStyle display_unit_style_;
	draw::TextStyle badge_style_;
	/// The badge of each state of the frame, by `logic::FrameState`.
	std::array<FrameSummary::Badge, logic::FRAME_STATES> badges_;
	/// The labels' font, whose changes the board hears. The fonts of its other texts are made from it.
	godot::Ref<godot::Font> heard_font_;
	/// The font `tabular` last made a tabular one of, and that one.
	godot::Ref<godot::Font> tabular_base_;
	godot::Ref<godot::Font> tabular_font_;
	std::array<godot::Color, ROLE_MAX> colours_{};
	double warning_share_ = GubbinsBudget::DEFAULT_WARNING_SHARE;
	float ui_scale_ = 1.0f;
	float row_pitch_ = 0.0f;
	RowDress dress_;
	godot::Ref<godot::StyleBox> card_box_;
	/// The room that the labels of a graph's scale take.
	float gutter_ = 0.0f;
	float section_gap_ = 0.0f;
	/// Its type's `panel` style box in the theme, which draws its background (null: a flat background).
	godot::Ref<godot::StyleBox> frame_;
	float padding_ = 0.0f;
	float value_width_ = 0.0f;
	float widest_text_ = 0.0f;

	/// The open's tweens, and when the board last started or stopped working.
	godot::Ref<godot::Tween> open_fade_;
	godot::Ref<godot::Tween> open_slide_;
	std::int64_t last_toggle_usec_ = 0;

	logic::SelfTime self_time_;
	std::int64_t last_self_usec_ = 0;
	std::int64_t text_writes_ = 0;
	bool module_on_ = false;
	bool active_ = false;
	bool built_ = false;
	// Set while `resize_to` resizes the board, so its own resize does not lay it out a second time.
	bool resizing_self_ = false;
	// Gives the board the suite's theme.
	UiThemeSlot theme_;
	// Set while it gives itself the host's theme, so the theme change that makes does not build it a second time.
	bool theming_self_ = false;
	// Set when a text row grew past the column, so the board lays out again at the end of the frame.
	bool relayout_ = false;
	bool dirty_ = true;
	// Set when the theme, the host or the scale changed, so the next build reads the theme again.
	bool restyle_ = true;
};

} // namespace gubbins
