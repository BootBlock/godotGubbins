#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/glyph_batch.h"
#include "core/draw/shaped_texts.h"
#include "core/draw/text_style.h"
#include "core/logic/value_format.h"

namespace gubbins::draw {

/// One piece of text of a view: a value a row shows, or a label. It keeps what it shows (a value's quantised key, or
/// the text), its colour and its place, and writes its glyphs only when one of those changes, so a value that holds
/// still costs a comparison.
///
/// It draws into its view's `GlyphBatch`: a value from the style's looked-up glyphs (no shaping), its unit in a colour
/// of its own after the style's unit gap, and a label with the glyphs that the batch's `ShapedTexts` keep for it. It reserves slots in the batch for its glyphs (a
/// value the most a value's text can hold, a label its own glyph count) and rewrites only them: a new text, colour or
/// place changes its own quads and nothing else. Text the batch cannot draw (a value in a font that lacks one of the
/// value glyphs, a font whose glyphs need the text server's own drawing, a glyph with an image but no texture, or a
/// label with a glyph no font has) is drawn by the text server into a canvas item of the cell's own instead, made under
/// the batch's parent.
class TextCell {
public:
	/// Writes into `batch` from now on (which outlives the cell).
	void create(GlyphBatch &batch);
	bool created() const { return reservation_.batch != nullptr; }

	/// Shows `value` in `unit` at `precision` digits, its number in `colour` and its unit in `unit_colour`, right-aligned
	/// to `right` (from the cell's place). Returns true when it wrote new text. A value the style cannot draw from glyphs
	/// is shaped as one line, all in `colour`.
	bool show_value(double value, logic::ValueUnit unit, std::int32_t precision, const godot::Color &colour,
			const godot::Color &unit_colour, const TextStyle &style, float right);
	/// Shows `text` in `colour`, starting at the cell's place. Returns true when it shaped new text.
	bool show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style);

	/// Draws the text shown in `colour` (a value's number), shaping nothing.
	void set_colour(const godot::Color &colour);
	/// Places the cell at `position` in the batch's parent.
	void move_to(const godot::Vector2 &position);
	void set_visible(bool visible);

	/// The width of the text shown, in pixels (0 before the first show).
	float width() const { return width_; }
	/// The colour of the text shown (a value's number).
	const godot::Color &colour() const { return colour_; }
	/// Whether it draws into a canvas item of its own (text its batch cannot draw).
	bool owns_item() const { return item_.exists(); }

private:
	/// One glyph to draw, the layer of its texture, and whether it is a value's unit.
	struct Placed : GlyphQuad {
		std::uint32_t layer = 0;
		bool unit = false;
	};

	/// The spans the cell holds in its batch, given back when it goes.
	struct Reservation {
		GlyphBatch *batch = nullptr;
		std::vector<GlyphBatch::Span> spans;

		Reservation() = default;
		~Reservation() { release_all(); }
		Reservation(const Reservation &) = delete;
		Reservation &operator=(const Reservation &) = delete;
		Reservation(Reservation &&other) noexcept :
				batch(std::exchange(other.batch, nullptr)), spans(std::exchange(other.spans, {})) {}
		Reservation &operator=(Reservation &&other) noexcept {
			if (this != &other) {
				release_all();
				batch = std::exchange(other.batch, nullptr);
				spans = std::exchange(other.spans, {});
			}
			return *this;
		}
		void release_all();
	};

	/// Shapes the value text `text` in `style`, which has no glyph for one of its characters.
	void shape_value(const godot::String &text, const TextStyle &style);
	/// Places the glyphs of the value text `text` from the style's glyph set.
	void place_value(std::string_view text, const TextStyle &style);
	/// Takes the glyphs of the label `text`, which the batch's texts shape at most once.
	void place_text(const godot::String &text, const TextStyle &style);
	/// Draws through the batch when `batched` (reserving the spans the placed glyphs need), else through an item of
	/// the cell's own, and draws the text. `restyled` when the style changed since the text was last drawn.
	void draw_as(bool batched, bool value, bool restyled);
	/// Gives each texture the placed glyphs use a span that holds them: a value's the most a value's text can hold,
	/// so a new value in the same style never reserves again (and keeps its spans, whichever glyphs it now uses); a
	/// label's its glyph count, and a label gives back the spans it no longer uses. A restyled cell first gives back
	/// every span it holds, so no span outlives the style it was reserved for. A span too small is replaced by a bigger
	/// one, reserved before the old is given back.
	void reserve_spans(bool value, bool restyled);
	/// Draws the text in its colour at its place: rewrites its quads, or records its own item.
	void redraw();

	static constexpr std::int64_t NOTHING = std::numeric_limits<std::int64_t>::min() + 1;

	Reservation reservation_;
	CanvasItem item_;
	std::vector<Placed> placed_;
	/// What the text server draws for the cell, and the line it shapes its values in.
	godot::Ref<godot::TextLine> line_;
	godot::Ref<godot::TextLine> value_line_;
	std::int64_t key_ = NOTHING;
	godot::String text_;
	// Whether the text shown is a value drawn from the glyph set (no line shaped for it).
	bool by_glyphs_ = false;
	bool batched_ = false;
	float width_ = 0.0f;
	godot::Color colour_;
	godot::Color unit_colour_;
	// The text's left end, from the cell's place.
	float x_ = 0.0f;
	godot::Vector2 position_;
	bool visible_ = true;
	std::uint64_t style_revision_ = 0;
	bool shaped_ = false;
};

} // namespace gubbins::draw
