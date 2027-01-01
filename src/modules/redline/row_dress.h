#pragma once

#include <cstdint>

#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/figures/figure_catalogue.h"

namespace gubbins {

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
		/// The bar beside a figure that has a budget; empty on a line.
		godot::Rect2 meter;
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

	/// Whether a row of `kind` stands in a card.
	bool in_card(FigureKind kind) const {
		return cards && kind != FigureKind::HEADING && kind != FigureKind::SUMMARY;
	}
	/// The height that a row of `kind` takes, with `table_lines` lines for a table. The summary of the frame has its own.
	float height(FigureKind kind, std::int32_t table_lines) const;
	/// The places of the parts of a row of `kind` in `rect`.
	Places places(FigureKind kind, const godot::Rect2 &rect) const;
};

} // namespace gubbins
