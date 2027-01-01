#pragma once

#include <cstdint>

#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/figures/figure_catalogue.h"

namespace gubbins {

/// How a card holds its label and its figure: one over the other, or both on one line.
enum class CardForm : std::uint8_t { STACKED, LINE };

/// Where the parts of a board's row go: on one line (the overlay), or in a card with the label over the figure (the
/// panel). The board gives it the measures of its theme at its scale.
struct RowDress {
	/// Where the parts of one row go, in the coordinates of its rect's parent.
	struct Places {
		godot::Vector2 label;
		float label_width = 0.0f;
		/// The top left of the room of the value.
		godot::Vector2 value;
		float value_width = 0.0f;
		godot::Rect2 graph;
		/// The bar of a figure that has a budget, beside its label in a stacked card; else empty. The budget itself stands
		/// under it, at the right end of the value's line.
		godot::Rect2 meter;
		/// Whether the value ends at the right edge of its room; else it starts at the left one.
		bool value_at_right = true;
		godot::Rect2 table;
	};

	bool cards = false;
	/// The height of a row on one line, and of a graph.
	float row_pitch = 0.0f;
	float graph_height = 0.0f;
	/// The space inside the edge of a card, and between two cards.
	godot::Vector2 card_inset;
	float card_gap = 0.0f;
	/// The heights of the lines of text: a label, a figure and a text on one line, the same in a card, and a heading.
	float label_line = 0.0f;
	float value_line = 0.0f;
	float card_label_line = 0.0f;
	float card_value_line = 0.0f;
	float heading_line = 0.0f;
	/// The space under a heading and under a graph on a line, and between a label and the graph in a card.
	float below = 0.0f;
	/// The thickness of a meter.
	float meter_height = 0.0f;
	float meter_width = 0.0f;
	/// The space between two parts of a card on one line.
	float part_gap = 0.0f;

	/// Whether a row of `kind` stands in a card.
	bool in_card(FigureKind kind) const {
		return cards && kind != FigureKind::HEADING && kind != FigureKind::SUMMARY;
	}
	/// The height that a row of `kind` takes, with `table_lines` lines for a table. The summary of the frame has its own.
	float height(FigureKind kind, std::int32_t table_lines) const;
	/// The height of a card on one line.
	float line_height() const { return card_inset.y * 2.0f + card_value_line; }
	/// The places of the parts of a row of `kind` in `rect`, a card in `form`.
	Places places(FigureKind kind, const godot::Rect2 &rect, CardForm form) const;
};

} // namespace gubbins
