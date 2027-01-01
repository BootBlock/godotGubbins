#include "modules/redline/table_cells.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include <godot_cpp/variant/packed_string_array.hpp>

namespace gubbins {

namespace {

/// The widest value a column is made for, with the space before it.
constexpr std::string_view WIDEST_COLUMN = "999.99 ms ";
/// The least room of a name beside the values, as wide as this many digits.
constexpr std::string_view LEAST_NAME = "00000000000000";
/// The width of a text that nothing fitted yet.
constexpr float NOT_FITTED = -1.0f;

} // namespace

float TableCells::column_width(const draw::TextStyle &values) {
	return values.value_width(WIDEST_COLUMN);
}

void TableCells::create(draw::GlyphBatch &batch, std::size_t lines, std::size_t columns) {
	texts_ = &batch.texts();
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
	slots_ = FIRST_SLOTS;
}

void TableCells::place(const godot::Rect2 &rect, const Rhythm &rhythm) {
	rect_ = rect;
	rhythm_ = rhythm;
	arrange();
}

std::size_t TableCells::slot_of(std::size_t line) const {
	// Each line of the note takes one, under the rows.
	const std::size_t note = rows_ + 1;
	return line < note ? line * step_ : note * step_ + (line - note);
}

void TableCells::arrange() {
	for (std::size_t index = 0; index < lines_.size(); ++index) {
		const godot::Vector2 at = rect_.position + godot::Vector2(0.0f, rhythm_.pitch * static_cast<float>(slot_of(index)));
		const godot::Vector2 values = at + godot::Vector2(0.0f, rhythm_.pitch * static_cast<float>(step_ - 1) + rhythm_.value_inset);
		lines_[index].name.move_to(at + godot::Vector2(0.0f, rhythm_.text_inset));
		for (draw::TextCell &value : lines_[index].values) {
			value.move_to(values);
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
		const draw::TextStyle &style, float width, draw::Cut cut) {
	if (line.whole == text && line.fitted_to == width) {
		return line.name.show_text(line.fitted, colour, style);
	}
	line.whole = text;
	line.fitted_to = width;
	line.fitted = texts_->cut(text, style, width, cut);
	return line.name.show_text(line.fitted, colour, style);
}

TableCells::Measures TableCells::measure(const FigureTable &table, const Styles &styles) const {
	Measures at;
	at.columns = std::min(headings_.size(), table.columns.size());
	at.column = column_width(styles.values);
	at.beside = std::max(0.0f, rect_.size.x - at.column * static_cast<float>(at.columns));
	// Where the values leave a name too little room, they stand under it.
	at.step = at.beside < styles.text.value_width(LEAST_NAME) ? 2 : 1;
	at.names = at.step > 1 ? rect_.size.x : at.beside;
	// The last line is always the note's, so a full table still has room for it.
	at.rows = std::min(table.rows.size(), lines_.size() > 2 ? lines_.size() - 2 : 0);
	return at;
}

bool TableCells::prepare(const FigureTable &table, const Styles &styles) {
	const bool resized = shown_width_ >= 0.0f && shown_width_ != rect_.size.x;
	if (lines_.empty() || resized) {
		return true;
	}
	const Measures at = measure(table, styles);
	const auto ready = [&](const Line &line, const godot::String &text, draw::Cut cut) {
		return (line.whole == text && line.fitted_to == at.names) || texts_->prepare(text, styles.text, at.names, cut);
	};
	if (!ready(lines_[0], table.name_heading, draw::Cut::END)) {
		return false;
	}
	for (std::size_t index = 0; index < at.columns; ++index) {
		if (const godot::String &heading = table.columns[index].heading; !texts_->holds(heading, styles.text)) {
			texts_->shape(heading, styles.text);
			return false;
		}
	}
	for (std::size_t index = 0; index < at.rows; ++index) {
		if (!ready(lines_[index + 1], table.rows[index].name, draw::Cut::START)) {
			return false;
		}
	}
	const std::size_t room = lines_.size() - std::min(lines_.size(), at.rows + 1);
	return room == 0 || table.note.is_empty() || (note_ == table.note && note_room_ == room) ||
			texts_->prepare_wrapped(table.note, styles.text, rect_.size.x, room);
}

std::int64_t TableCells::show(const FigureTable &table, const Styles &styles, const Colours &colours) {
	if (lines_.empty()) {
		return 0;
	}
	std::int64_t written = 0;
	const Measures at = measure(table, styles);
	const std::size_t columns = at.columns;
	const float names = at.names;
	const auto right_of = [&at](std::size_t index) { return at.beside + at.column * static_cast<float>(index + 1); };
	if (shown_width_ != rect_.size.x) {
		shown_width_ = rect_.size.x;
		slots_ = 0;
	}
	if (at.step != step_ || at.rows != rows_) {
		step_ = at.step;
		rows_ = at.rows;
		arrange();
	}

	use(lines_[0], true, true);
	written += show_text(lines_[0], table.name_heading, colours.heading, styles.text, names, draw::Cut::END) ? 1 : 0;
	for (std::size_t index = 0; index < columns; ++index) {
		draw::TextCell &heading = headings_[index];
		written += heading.show_text(table.columns[index].heading, colours.heading, styles.text) ? 1 : 0;
		heading.move_to(rect_.position +
				godot::Vector2(std::max(0.0f, right_of(index) - heading.width()),
						rhythm_.pitch * static_cast<float>(step_ - 1) + rhythm_.text_inset));
	}

	for (std::size_t index = 0; index < rows_; ++index) {
		const FigureTable::Row &row = table.rows[index];
		Line &line = lines_[index + 1];
		use(line, true, true);
		written += show_text(line, row.name, colours.name, styles.text, names, draw::Cut::START) ? 1 : 0;
		for (std::size_t value = 0; value < columns; ++value) {
			const FigureTable::Column &shown = table.columns[value];
			written += line.values[value].show_value(row.values[value], shown.unit, shown.precision, colours.value,
							   colours.unit, styles.values, right_of(value)) ?
					1 :
					0;
		}
	}
	written += show_note(table.note, colours.note, styles.text);
	return written;
}

std::int64_t TableCells::show_note(const godot::String &note, const godot::Color &colour, const draw::TextStyle &style) {
	const std::size_t first = rows_ + 1;
	if (first >= lines_.size()) {
		return 0;
	}
	const std::size_t room = lines_.size() - first;
	if (note_ != note || note_fitted_to_ != rect_.size.x || note_room_ != room) {
		note_ = note;
		note_fitted_to_ = rect_.size.x;
		note_room_ = room;
		note_lines_ = note.is_empty() ? std::vector<godot::String>() : texts_->wrap(note, style, rect_.size.x, room);
	}
	std::int64_t written = 0;
	for (std::size_t index = first; index < lines_.size(); ++index) {
		const std::size_t part = index - first;
		const bool used = part < note_lines_.size();
		use(lines_[index], used, false);
		if (!used) {
			continue;
		}
		Line &line = lines_[index];
		line.fitted = note_lines_[part];
		// Only the last of its lines can be cut, and it tells the whole note.
		line.whole = part + 1 == note_lines_.size() && !note.ends_with(line.fitted) ? note : line.fitted;
		// The next row in this line is fitted again.
		line.fitted_to = NOT_FITTED;
		written += line.name.show_text(line.fitted, colour, style) ? 1 : 0;
	}
	slots_ = std::max(slots_, static_cast<std::int32_t>(slot_of(first + note_lines_.size())));
	return written;
}

std::int64_t TableCells::line_at(float y) const {
	if (rhythm_.pitch <= 0.0f || y < rect_.position.y) {
		return -1;
	}
	const auto slot = static_cast<std::size_t>(std::floor((y - rect_.position.y) / rhythm_.pitch));
	const std::size_t note = (rows_ + 1) * step_;
	const std::size_t line = slot < note ? slot / step_ : rows_ + 1 + (slot - note);
	return line >= 1 && line < lines_.size() && lines_[line].used ? static_cast<std::int64_t>(line) : -1;
}

godot::String TableCells::cut_text(std::int64_t line) const {
	if (line < 0 || line >= static_cast<std::int64_t>(lines_.size())) {
		return godot::String();
	}
	const Line &shown = lines_[static_cast<std::size_t>(line)];
	return shown.fitted != shown.whole ? shown.whole : godot::String();
}

godot::String TableCells::cut_texts() const {
	godot::PackedStringArray texts;
	for (const Line &line : lines_) {
		if (line.used && line.fitted != line.whole) {
			texts.push_back(line.whole);
		}
	}
	return godot::String("\n").join(texts);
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
