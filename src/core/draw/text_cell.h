#pragma once

#include <cstdint>
#include <limits>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "core/logic/value_format.h"

namespace gubbins::draw {

/// The font a view writes in. `revision` moves whenever the font or its size changes, so a cell shaped in an older one
/// shapes again once, and a cell in the current one never does.
struct TextStyle {
	godot::Ref<godot::Font> font;
	std::int32_t size = 16;
	std::uint64_t revision = 0;
};

/// One piece of text of a view, in a canvas item of its own: a value a row shows, or a label. It keeps what it shows
/// (a value's quantised key, or the text) and its colour, and shapes its text (a cached `TextLine`) and records its item
/// only when one of those changes, so a value that holds still costs a comparison and a value that changes re-records
/// one small item and nothing else.
class TextCell {
public:
	/// Makes the cell's item under `parent`.
	void create(const godot::RID &parent);
	/// Frees the item and the shaped text, and forgets what it showed.
	void reset();

	/// Shows `value` in `unit` at `precision` digits, in `colour`, right-aligned to `right` (its item's own x). Returns
	/// true when it shaped new text.
	bool show_value(double value, logic::ValueUnit unit, std::int32_t precision, const godot::Color &colour,
			const TextStyle &style, float right);
	/// Shows `text` in `colour`, starting at x 0 of its item. Returns true when it shaped new text.
	bool show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style);

	/// Places the cell's item at `position` in its parent.
	void move_to(const godot::Vector2 &position) { item_.move_to(position); }
	void set_visible(bool visible) { item_.set_visible(visible); }

	/// The width of the text shown, in pixels (0 before the first show).
	float width() const;
	/// The height of a line in the style it was shaped in (0 before the first show).
	float line_height() const;

	const godot::RID &rid() const { return item_.rid(); }

private:
	/// Shapes `text` in `style`, unless it is what is shaped already.
	void shape(const godot::String &text, const TextStyle &style);
	void record(const godot::Color &colour, float x);

	static constexpr std::int64_t NOTHING = std::numeric_limits<std::int64_t>::min() + 1;

	CanvasItem item_;
	godot::Ref<godot::TextLine> line_;
	std::int64_t key_ = NOTHING;
	godot::String text_;
	godot::Color colour_;
	float x_ = 0.0f;
	std::uint64_t style_revision_ = 0;
	bool shaped_ = false;
};

} // namespace gubbins::draw
