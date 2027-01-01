#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/draw/glyph_batch.h"
#include "core/draw/text_cell.h"
#include "core/draw/shaped_texts.h"
#include "core/figures/figure_table.h"

namespace gubbins {

/// The text of one table a board shows (`FigureTable`): a line of headings, a line for each row, and the note on the line
/// after them. Its cells are made once for the lines the figure takes, and each writes only when what it shows changed.
class TableCells {
public:
	struct Colours {
		godot::Color heading;
		godot::Color name;
		godot::Color value;
		godot::Color unit;
		godot::Color note;
	};

	/// The font of its names, headings and note, and that of its values.
	struct Styles {
		const draw::TextStyle &text;
		const draw::TextStyle &values;
	};

	/// The height of its lines, and from the top of a line to the top of its text and of its values.
	struct Rhythm {
		float pitch = 0.0f;
		float text_inset = 0.0f;
		float value_inset = 0.0f;
	};

	/// The width of a column of values in the style `values`, and the least a name is given, in the board's units before its scale.
	static constexpr float NAME_WIDTH = 150.0f;
	static float column_width(const draw::TextStyle &values);
	/// The heights of a line that a table takes before it has content: its headings, a row and a note.
	static constexpr std::int32_t FIRST_SLOTS = 3;

	/// Makes the cells of a table of `lines` lines (its headings' and its note's among them) and `columns` columns of
	/// values, which write into `batch`.
	void create(draw::GlyphBatch &batch, std::size_t lines, std::size_t columns);
	bool exists() const { return !lines_.empty(); }

	/// Places the table in `rect`, its lines in `rhythm`.
	void place(const godot::Rect2 &rect, const Rhythm &rhythm);
	void set_visible(bool visible);
	/// Shapes one text of `table` that it will show and that is not shaped yet. Whether none is left, so that `show` shapes
	/// nothing. A table that got a new width while it shows is not prepared, so that it follows the width at once.
	bool prepare(const FigureTable &table, const Styles &styles);
	/// Shows `table`, and answers the texts it wrote.
	std::int64_t show(const FigureTable &table, const Styles &styles, const Colours &colours);

	/// The line of a row or of the note at `y` (from the parent's top), or -1 for the headings and an empty line.
	std::int64_t line_at(float y) const;
	/// The whole text of the line `line_at` answered, where the table shows it cut short; else empty.
	godot::String cut_text(std::int64_t line) const;
	/// The heights of a line that its content takes. It only grows while the width holds, so the rows under it stay calm.
	std::int32_t slots() const { return slots_; }
	/// The whole text of each line that the table shows cut short, a line each.
	godot::String cut_texts() const;

	/// The cells that draw into a canvas item of their own.
	std::int64_t own_items() const;

private:
	struct Line {
		draw::TextCell name;
		std::vector<draw::TextCell> values;
		/// The name (or the note) as it was given, and as it fits.
		godot::String whole;
		godot::String fitted;
		float fitted_to = -1.0f;
		bool used = false;
	};

	/// How a table stands in the width it has.
	struct Measures {
		std::size_t columns = 0;
		std::size_t rows = 0;
		/// The width of a column of values, and the room beside them all.
		float column = 0.0f;
		float beside = 0.0f;
		/// How many heights of a line a row takes, and the room of a name.
		std::size_t step = 1;
		float names = 0.0f;
	};
	Measures measure(const FigureTable &table, const Styles &styles) const;

	/// Shows `text` on `line`, cut to `width` where it is longer, and answers whether it wrote it.
	bool show_text(Line &line, const godot::String &text, const godot::Color &colour, const draw::TextStyle &style,
			float width, draw::Cut cut);
	void use(Line &line, bool used, bool with_values);

	draw::ShapedTexts *texts_ = nullptr;
	std::vector<Line> lines_;
	std::vector<draw::TextCell> headings_;
	godot::Rect2 rect_;
	Rhythm rhythm_;
	/// The height of a line that the line with this index starts at.
	std::size_t slot_of(std::size_t line) const;
	/// Moves each line to its place.
	void arrange();
	/// Shows the note under the rows, over as many lines as it needs and as are free. How many texts it wrote.
	std::int64_t show_note(const godot::String &note, const godot::Color &colour, const draw::TextStyle &style);

	std::size_t rows_ = 0;
	/// How many heights of a line a row takes: 2 where its values stand under its name.
	std::size_t step_ = 1;
	std::int32_t slots_ = FIRST_SLOTS;
	/// The width that `slots_` counts for.
	float shown_width_ = -1.0f;
	/// The note as it was given, and as its lines fit the width and the room.
	godot::String note_;
	std::vector<godot::String> note_lines_;
	float note_fitted_to_ = -1.0f;
	std::size_t note_room_ = 0;
	bool visible_ = true;
};

} // namespace gubbins
