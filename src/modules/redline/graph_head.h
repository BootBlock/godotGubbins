#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/glyph_batch.h"
#include "core/draw/shaped_texts.h"
#include "core/draw/text_cell.h"
#include "core/draw/text_style.h"
#include "core/figures/figure_catalogue.h"
#include "core/palettes.h"

namespace gubbins {

class GubbinsHost;

/// What stands beside the name of a graph: the names of its curves, each in the colour of its curve, and at the right edge
/// the time that a frame gets a mark over and the longest marked frame.
class GraphHead {
public:
	/// How a board wears it.
	struct Wear {
		const draw::TextStyle &style;
		const std::array<godot::Color, ROLE_MAX> &colours;
		/// The space between two of its texts.
		float gap;
	};
	/// The line that it stands on: its left end, where the name of the graph ends from there, and its width.
	struct Room {
		godot::Vector2 at;
		float from;
		float width;
	};

	/// Makes its texts in `text`. `figure` is a graph. A graph of one curve is named by its label, so it gets no more names.
	/// Only a board that `tells_marks` tells about the marks.
	void create(draw::GlyphBatch &text, const Figure &figure, const GubbinsHost &host, bool tells_marks);

	/// Takes the time that a frame gets a mark over and the longest marked frame, each 0 for none. Whether a text of it changes.
	bool set_marks(double over_ms, double longest_ms);
	/// Shows it in `room`. What has no room is left out: first the longest frame, then the limit, then the names. How many
	/// texts it wrote.
	std::int64_t place(const Room &room, const Wear &wear, const GubbinsHost &host);
	void hide();
	/// The width of its names, each with the space before it.
	float names_width(draw::ShapedTexts &texts, const Wear &wear) const;

	/// From which frame time on a frame gets a mark, and the longest marked frame, as a tooltip tells them. `most` is how many
	/// marks stay. Empty while no frame can get one.
	godot::String marks_text(const GubbinsHost &host, std::int64_t most) const;
	/// A diagnostic: adds the colour of each name that it has to `words`.
	void add_words(godot::Dictionary &words) const;
	/// The canvas items it draws with.
	std::int64_t item_count() const;

private:
	struct Name {
		godot::String text;
		draw::TextCell cell;
	};

	/// Shows the names after the name of the graph, or hides them where they have no room. Where the last shown text ends.
	float place_names(const Room &room, const Wear &wear, std::int64_t &written);

	/// By the place of the curve in the graph, from the bottom. Only the first `named_` have a text.
	std::array<Name, GRAPH_SERIES> names_;
	std::size_t named_ = 0;
	draw::TextCell limit_;
	draw::TextCell longest_;
	bool tells_marks_ = false;
	double over_ms_ = 0.0;
	double longest_ms_ = 0.0;
	/// The same as the texts tell them, 0 for none.
	std::int64_t over_told_ = 0;
	std::int64_t longest_told_ = 0;
};

} // namespace gubbins
