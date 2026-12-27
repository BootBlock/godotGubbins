#include "modules/redline/table_cells.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace gubbins {

namespace {

/// The widest value a column is made for, with the space before it.
constexpr std::string_view WIDEST_COLUMN = "999.99 ms ";
const char32_t *const ELLIPSIS = U"\u2026";

float width_of(const godot::String &text, const draw::TextStyle &style) {
	return static_cast<float>(
			style.font->get_string_size(text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, style.size).x);
}

} // namespace

float TableCells::column_width(const draw::TextStyle &values) {
	return values.value_width(WIDEST_COLUMN);
}

godot::String TableCells::fit(const godot::String &text, const draw::TextStyle &style, float width, Cut cut) {
	if (style.font.is_null() || width_of(text, style) <= width) {
		return text;
	}
	const auto without = [&](int64_t count) {
		return cut == Cut::START ? godot::String(ELLIPSIS) + text.substr(count) :
								   text.substr(0, text.length() - count) + godot::String(ELLIPSIS);
	};
	// The fewest characters cut that make it fit.
	int64_t low = 1;
	int64_t high = text.length();
	while (low < high) {
		const int64_t middle = (low + high) / 2;
		if (width_of(without(middle), style) <= width) {
			high = middle;
		} else {
			low = middle + 1;
		}
	}
	return without(low);
}

void TableCells::create(draw::GlyphBatch &batch, std::size_t lines, std::size_t columns) {
	lines_.clear();
	lines_.resize(std::max<std::size_t>(lines, 1));
	headings_.clear();
	headings_.resize(columns);
	for (std::size_t index = 0; index < lines_.size(); ++index) {
		Line &line = lines_[index];
		line.name.create(batch);
		// The headings are words, so the first line has cells of its own for them, and the last has the note alone.
		if (index > 0 && index + 1 < lines_.size()) {
			line.values.resize(columns);
			for (draw::TextCell &value : line.values) {
				value.create(batch);
			}
		}
	}
	for (draw::TextCell &heading : headings_) {
		heading.create(batch);
	}
	rows_ = 0;
}

void TableCells::place(const godot::Rect2 &rect, const Rhythm &rhythm) {
	rect_ = rect;
	rhythm_ = rhythm;
	for (std::size_t index = 0; index < lines_.size(); ++index) {
		const godot::Vector2 at = rect.position + godot::Vector2(0.0f, rhythm.pitch * static_cast<float>(index));
		lines_[index].name.move_to(at + godot::Vector2(0.0f, rhythm.text_inset));
		for (draw::TextCell &value : lines_[index].values) {
			value.move_to(at + godot::Vector2(0.0f, rhythm.value_inset));
		}
	}
}

void TableCells::use(Line &line, bool used, bool with_values) {
	line.used = used;
	line.name.set_visible(visible_ && used);
	for (draw::TextCell &value : line.values) {
		value.set_visible(visible_ && used && with_values);
	}
}

void TableCells::set_visible(bool visible) {
	visible_ = visible;
	for (std::size_t index = 0; index < lines_.size(); ++index) {
		use(lines_[index], lines_[index].used, index <= rows_);
	}
	for (draw::TextCell &heading : headings_) {
		heading.set_visible(visible);
	}
}

bool TableCells::show_text(Line &line, const godot::String &text, const godot::Color &colour,
		const draw::TextStyle &style, float width, Cut cut) {
	if (line.whole != text || line.fitted_to != width) {
		line.whole = text;
		line.fitted = fit(text, style, width, cut);
		line.fitted_to = width;
	}
	return line.name.show_text(line.fitted, colour, style);
}

std::int64_t TableCells::show(const FigureTable &table, const Styles &styles, const Colours &colours) {
	if (lines_.empty()) {
		return 0;
	}
	std::int64_t written = 0;
	const std::size_t columns = std::min(headings_.size(), table.columns.size());
	const float column = column_width(styles.values);
	const float names = std::max(0.0f, rect_.size.x - column * static_cast<float>(columns));
	const auto right_of = [&](std::size_t index) { return names + column * static_cast<float>(index + 1); };

	use(lines_[0], true, true);
	written += show_text(lines_[0], table.name_heading, colours.heading, styles.text, names, Cut::END) ? 1 : 0;
	for (std::size_t index = 0; index < columns; ++index) {
		draw::TextCell &heading = headings_[index];
		written += heading.show_text(table.columns[index].heading, colours.heading, styles.text) ? 1 : 0;
		heading.move_to(rect_.position +
				godot::Vector2(std::max(0.0f, right_of(index) - heading.width()), rhythm_.text_inset));
	}

	// The last line is always the note's, so a full table still has room for it.
	rows_ = std::min(table.rows.size(), lines_.size() > 2 ? lines_.size() - 2 : 0);
	for (std::size_t index = 0; index < rows_; ++index) {
		const FigureTable::Row &row = table.rows[index];
		Line &line = lines_[index + 1];
		use(line, true, true);
		written += show_text(line, row.name, colours.name, styles.text, names, Cut::START) ? 1 : 0;
		for (std::size_t value = 0; value < columns; ++value) {
			const FigureTable::Column &shown = table.columns[value];
			written += line.values[value].show_value(row.values[value], shown.unit, shown.precision, colours.value,
							   colours.unit, styles.values, right_of(value)) ?
					1 :
					0;
		}
	}
	const std::size_t note = rows_ + 1;
	for (std::size_t index = note; index < lines_.size(); ++index) {
		use(lines_[index], index == note && !table.note.is_empty(), false);
	}
	if (note < lines_.size() && !table.note.is_empty()) {
		written += show_text(lines_[note], table.note, colours.note, styles.text, rect_.size.x, Cut::END) ? 1 : 0;
	}
	return written;
}

std::int64_t TableCells::line_at(float y) const {
	if (rhythm_.pitch <= 0.0f || y < rect_.position.y) {
		return -1;
	}
	const auto line = static_cast<std::size_t>(std::floor((y - rect_.position.y) / rhythm_.pitch));
	return line >= 1 && line < lines_.size() && lines_[line].used ? static_cast<std::int64_t>(line) : -1;
}

godot::String TableCells::cut_text(std::int64_t line) const {
	if (line < 0 || line >= static_cast<std::int64_t>(lines_.size())) {
		return godot::String();
	}
	const Line &shown = lines_[static_cast<std::size_t>(line)];
	return shown.fitted != shown.whole ? shown.whole : godot::String();
}

std::int64_t TableCells::own_items() const {
	std::int64_t count = 0;
	for (const Line &line : lines_) {
		count += line.name.owns_item() ? 1 : 0;
		count += std::count_if(line.values.begin(), line.values.end(),
				[](const draw::TextCell &value) { return value.owns_item(); });
	}
	return count +
			std::count_if(headings_.begin(), headings_.end(),
					[](const draw::TextCell &heading) { return heading.owns_item(); });
}

} // namespace gubbins
