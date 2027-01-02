#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/glyph_batch.h"
#include "core/draw/graph_guides.h"
#include "core/draw/graph_strip.h"
#include "core/draw/text_cell.h"
#include "core/figures/figure_catalogue.h"
#include "core/hitch_marks.h"
#include "core/logic/graph_scale.h"

namespace gubbins {

/// One graph of a board: its strip, its axis with the guides and their labels, and the hitches marked on it.
class BoardGraph {
public:
	/// How a board wears its graphs: the style and the colours of the guides' labels, and the room at the right of the
	/// plot that they stand in.
	struct Wear {
		const draw::TextStyle &scale;
		const godot::Color &muted;
		godot::Color budget;
		float gutter;
	};

	/// Makes its labels in `text`, for an axis that never falls below `budget` (NAN or 0 for none).
	void create(draw::GlyphBatch &text, double budget);
	/// Makes its strip under `parent`, on the layer `layer` of `material`.
	void attach(const godot::RID &parent, std::int32_t draw_index, draw::GraphMaterial &material, std::uint32_t layer);

	/// Draws the samples that `figure` names, with the hitches of `hitches` (null for none) marked. The axis follows the series
	/// alone, so one long wait does not make them flat. Whether the axis has a new top (`target_top`),
	/// which the board eases to with `show_top`.
	bool draw(const Figure &figure, const GubbinsSampler &sampler, const HitchMarks *hitches, bool smooth);
	/// Chooses the guides for the new top.
	void choose_guides(logic::ValueUnit unit, const Wear &wear);
	/// Draws the axis up to `top` and moves the labels to their lines. How many texts it wrote.
	std::int64_t show_top(float top, const Wear &wear);
	float shown_top() const { return shown_top_; }
	float target_top() const { return scale_.top(); }
	/// The whole time of the longest marked frame as last drawn, in milliseconds. 0 for none.
	float longest_mark_ms() const { return longest_mark_ms_; }

	/// Moves it to `area`, or hides it. How many texts it wrote.
	std::int64_t place(const godot::Rect2 &area, bool in_view, const Wear &wear);
	void restart() { strip_.restart(); }
	void resend_drawn() { strip_.resend_drawn(); }
	const draw::GraphStrip &strip() const { return strip_; }
	/// The canvas items it draws with.
	std::int64_t item_count() const;

	/// The frame of the hitch marked within a few pixels of `position` (in the coordinates of its area), or -1.
	std::int64_t mark_at(const godot::Vector2 &position, float ui_scale) const;

private:
	/// Writes each label beside its line, right of the plot, and hides it while its line is outside the graph.
	std::int64_t place_guides(const Wear &wear);
	void mark_hitches(const GubbinsSampler &sampler, const HitchMarks *hitches, std::size_t held);

	draw::GraphStrip strip_;
	logic::GraphScale scale_;
	draw::GraphGuides guides_;
	/// The labels of the grid lines, then the budget line's.
	std::array<draw::TextCell, draw::GraphGuides::MAX_GRID + 1> labels_;
	/// The plot and its labels, and the plot alone.
	godot::Rect2 area_;
	godot::Rect2 plot_;
	float budget_ = 0.0f;
	logic::ValueUnit unit_ = logic::ValueUnit::NONE;
	/// The axis's top as drawn, and the one its guides were chosen for.
	float shown_top_ = 0.0f;
	float guides_top_ = 0.0f;
	bool in_view_ = true;
	/// The marked hitches as last drawn: each one's frame, how far before the newest sample it lies, and the sampler's newest
	/// frame then.
	std::vector<std::int64_t> marks_;
	std::vector<std::uint32_t> mark_ago_;
	std::int64_t marks_newest_ = 0;
	float longest_mark_ms_ = 0.0f;
};

} // namespace gubbins
