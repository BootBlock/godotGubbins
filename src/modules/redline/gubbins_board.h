#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/default_palette.h"
#include "core/draw/canvas_item.h"
#include "core/draw/glyph_batch.h"
#include "core/draw/graph_strip.h"
#include "core/draw/text_cell.h"
#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/gubbins_host.h"
#include "core/gubbins_probes.h"
#include "core/hitch_marks.h"
#include "core/logic/bands.h"
#include "core/logic/graph_scale.h"
#include "core/logic/rate_clock.h"
#include "core/logic/refresh_spread.h"
#include "core/logic/self_time.h"
#include "core/ui_theme_slot.h"
#include "modules/redline/gubbins_pins.h"

namespace gubbins {

/// What the panel and the overlay share: a list of figures shown as rows (a value, a graph, a heading or a text such as
/// "Bound by"), read at each figure's own rate while the board is shown, and nothing at all while it is not. Its text is drawn in glyph batches
/// (`draw::GlyphBatch`, a canvas item a glyph texture however many rows there are) and its graphs in an item each
/// sharing one material (`draw::GraphMaterial`), so the engine draws a board in a few batches whatever its rows.
///
/// While it is shown it holds the hitch recorder (where Capture runs and `gubbins/capture/hitches` is on) and marks each
/// hitch it keeps on its graphs, at the hitch's frame.
///
/// While it is hidden, out of the tree, or its module is off, a board processes nothing, holds no probe and no
/// sampler, polls no source and listens to no host: its only cost is its existence. Shown, each frame costs a clock
/// comparison a rate; a due rate reads only its rows in view, a row writes its glyphs or graph only when what it
/// shows changed, and the batches send their quads at the end of the frame only when one changed. The board times its
/// own work (`get_self_time_mean_usec`, over the last 10 seconds).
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

	/// Whether it is shown and working.
	bool is_active() const { return active_; }

	/// Its own time a frame, in microseconds: the mean and the worst of the last 10 seconds.
	double get_self_time_mean_usec() const;
	int64_t get_self_time_worst_usec() const;
	/// Its own time in the last frame it worked, in microseconds, for a harness that times every frame.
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
	static constexpr std::int32_t DRAW_GRAPHS = 1;
	static constexpr std::int32_t DRAW_MARKERS = 2;

	/// One figure the board shows.
	struct Row {
		godot::String id;
		/// The figure, or nothing for an id no one knows (shown as such).
		std::optional<Figure> figure;
		/// The feed of its family, for a family's figure (the board's `FigureHold` owns it), else null.
		FigureFeed *feed = nullptr;
		draw::TextCell label;
		draw::TextCell value;
		draw::GraphStrip graph;
		logic::GraphScale scale;
		/// The figure's budget at the tier in force, read when the board is built or its host changes.
		double budget = 0.0;
		/// Where it sits in its parent item, laid out by the board's subclass.
		godot::Rect2 rect;
		/// Whether it is in view: a row out of view reads and records nothing.
		bool in_view = true;
		/// A graph's marked hitches as last drawn: each one's frame, and the sampler's newest frame then.
		std::vector<std::int64_t> marks;
		std::int64_t marks_newest = 0;

		FigureKind kind() const { return figure.has_value() ? figure->kind : FigureKind::VALUE; }
	};

	/// Shows the figures `ids`, in order; built at once when the board is active, else when it next is. An id whose
	/// module does not run (`figure_missing_module`) is left out quietly; an id no one knows is shown as such.
	void set_items(const godot::PackedStringArray &ids);
	const godot::PackedStringArray &items() const { return items_; }

	/// The item the rows are made under; a board that scrolls or clips gives its own.
	virtual godot::RID rows_parent() const { return get_canvas_item(); }
	/// Lays out the rows (sets each one's `rect` and `in_view`, and moves its cells); called by `lay_out`.
	virtual void place_rows() = 0;
	/// Lays the board out (`place_rows`) and sends the text it moved: after a build, a resize, a restyle or a scroll.
	void lay_out();
	/// The canvas items a subclass draws with of its own, for `get_draw_item_count`.
	virtual int64_t own_draw_item_count() const { return 0; }
	/// The space inside its edge when the theme gives its type no `panel` style box.
	virtual float default_padding() const = 0;
	/// The space between its edge and what it draws, at its UI scale: the left content margin of its type's `panel`
	/// style box in the theme (one margin for every side), else `default_padding`.
	float padding() const { return scaled(padding_); }
	/// Scrolls each graph in view on by the samples taken since it was drawn (one instance parameter a graph).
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

	/// Moves a row's cells to its `rect` (label at the left, value right-aligned to the rect's right edge) and shows or
	/// hides it; a row in view is read at once.
	void place_row(Row &row, bool in_view);
	/// Reads and shows `row` now.
	void refresh(Row &row);
	/// Rebuilds the rows from `items()` now (when active).
	void rebuild();

	const draw::TextStyle &text_style() const { return style_; }
	const godot::Color &colour(PaletteRole role) const { return colours_[role]; }
	float scaled(float units) const { return units * ui_scale_; }
	/// The height of one line of text in the board's style.
	float line_height() const { return line_height_; }
	/// The height `row` takes: a line, and a graph's own height at `graph_share` of its figure's.
	float row_height(const Row &row, float graph_share = 1.0f) const {
		return row.kind() == FigureKind::GRAPH ? line_height_ + scaled(row.figure->height * graph_share) : line_height_;
	}
	/// Draws the board's background over `size`, or none when not `shown`.
	void draw_background(const godot::Vector2 &size, bool shown);
	/// Sizes the board to `size` from its own layout (a board that fits its rows), without laying it out again for the
	/// resize that causes.
	void resize_to(const godot::Vector2 &size);
	/// The widest label of the rows built.
	float widest_label() const;
	/// The width a value takes at most, in the board's style.
	float value_width() const { return value_width_; }
	/// The width the value column needs: a value's, or the widest text a text row has shown (which only grows, so a
	/// verdict that changes never makes the board jump back and forth).
	float column_width() const { return std::max(value_width_, widest_text_); }
	std::vector<Row> &rows() { return rows_; }
	const std::vector<Row> &rows() const { return rows_; }
	const godot::Ref<GubbinsHost> &host() const { return host_; }
	/// Counts a text a subclass shaped of its own.
	void count_text_write() { ++text_writes_; }
	/// The glyph batch for a subclass's own text, under the board's own item (unclipped, unscrolled).
	draw::GlyphBatch &own_text() { return own_text_; }
	/// The tooltip of the hitch marked on `row`'s graph at `position` (in the rows' parent's coordinates), within a few
	/// pixels; empty where none is marked there.
	godot::String mark_tooltip(const Row &row, const godot::Vector2 &position) const;
	/// The frame of the hitch marked on `row`'s graph at `position`, or -1.
	std::int64_t mark_at(const Row &row, const godot::Vector2 &position) const;

private:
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
	/// Refreshes the next `count` rows in view of `group`, from its cursor on.
	void refresh_next(RateGroup &group, std::size_t count, const FigureContext &reading);

	void update_activity(bool leaving = false);
	void build();
	void read_host();
	/// Holds what the rows read (`FigureHold`), the render time measured on the board's own viewport.
	void hold_figures();
	void on_host_changed();
	void relay_pins_changed();
	void refresh_value(Row &row, const FigureContext &context);
	/// Shows a text row's text (a family's verdict, such as "Bound by"), right-aligned in its row.
	void refresh_text(Row &row);
	/// The colour of a value in `band`, or that of `fallback` in none.
	const godot::Color &band_colour(logic::Band band, PaletteRole fallback) const;
	void refresh_graph(Row &row);
	/// Writes the hitches the recorder keeps that `row`'s graph holds into its marks and `mark_ago_`.
	void mark_hitches(Row &row, const GubbinsSampler &sampler, std::size_t held);
	/// Holds the hitch recorder while the board works, or lets it go.
	void hold_hitches(bool held);
	/// Sends the text written since the last flush.
	void flush_text();

	godot::PackedStringArray items_;
	// The batches and the graph material outlive the rows (and a subclass's cells) that write into them.
	draw::GlyphBatch rows_text_;
	draw::GlyphBatch own_text_;
	draw::GraphMaterial graphs_;
	std::vector<Row> rows_;
	std::vector<RateGroup> groups_;

	godot::Ref<GubbinsHost> host_;
	mutable godot::Ref<GubbinsPins> pins_;
	/// Under every other item the board makes.
	draw::CanvasItem background_;
	/// What its rows read, held while it works.
	FigureHold hold_;
	/// The hitch recorder, while the board works and the project lets it hold one (else null).
	HitchMarks *hitches_ = nullptr;
	/// The marks of the graph being drawn, by how far before its newest sample each lies.
	std::vector<std::uint32_t> mark_ago_;
	std::int64_t catalogue_revision_ = -1;
	/// The rows that are graphs, which scroll each frame.
	std::vector<std::uint32_t> graph_rows_;

	draw::TextStyle style_;
	std::array<godot::Color, ROLE_MAX> colours_{};
	double warning_share_ = GubbinsBudget::DEFAULT_WARNING_SHARE;
	float ui_scale_ = 1.0f;
	float line_height_ = 0.0f;
	/// Its type's `panel` style box in the theme, which draws its background (null: a flat background).
	godot::Ref<godot::StyleBox> frame_;
	float padding_ = 0.0f;
	float value_width_ = 0.0f;
	float widest_text_ = 0.0f;

	logic::SelfTime self_time_;
	std::int64_t last_self_usec_ = 0;
	std::int64_t text_writes_ = 0;
	bool module_on_ = false;
	bool active_ = false;
	bool built_ = false;
	// Set while `resize_to` resizes the board, so its own resize does not lay it out a second time.
	bool resizing_self_ = false;
	// The suite's theme it wears, unless the game gave it one.
	UiThemeSlot theme_;
	// Set while it gives itself the host's theme, so the theme change that makes does not build it a second time.
	bool theming_self_ = false;
	// Set when a text row grew past the column, so the board lays out again at the end of the frame.
	bool relayout_ = false;
	bool dirty_ = true;
};

} // namespace gubbins
