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
#include "core/logic/self_time.h"

namespace gubbins {

class GubbinsHost;

/// The cost of the panel itself, as its footer tells it: the words "mean" and "worst", each in its colour and before its value.
class PanelCosts {
public:
	/// How the panel wears them.
	struct Wear {
		const draw::TextStyle &label;
		const draw::TextStyle &figure;
		godot::Color mean;
		godot::Color worst;
		/// The colour of the values and of their units.
		godot::Color quiet;
		/// The space before each word and each value.
		float gap;
		/// From the top of their line to the top of a word, and to that of a value.
		float label_down;
		float figure_down;
	};

	/// Makes their texts in `text`.
	void create(draw::GlyphBatch &text);
	/// Takes the words from `host`, and measures them in `style`, that of `Wear::label`.
	void name(const GubbinsHost &host, draw::ShapedTexts &texts, const draw::TextStyle &style);

	/// The width that they take, the same for each usual value, so that a new value moves nothing.
	float width(const Wear &wear) const;
	/// Puts them on the line that ends at `end`, its top right corner. How many texts it wrote.
	std::int64_t place(const godot::Vector2 &end, const Wear &wear);
	/// Shows `costs`, both of one moment. How many texts it wrote.
	std::int64_t show(const logic::SelfTime::Costs &costs, const Wear &wear);

	/// The costs that it shows now.
	const logic::SelfTime::Costs &shown() const { return shown_; }
	/// A diagnostic: each word, and the colour that it is drawn in.
	godot::Dictionary words() const;
	/// The canvas items it draws with.
	std::int64_t item_count() const;

private:
	struct Cost {
		godot::String word;
		float word_width = 0.0f;
		draw::TextCell label;
		draw::TextCell value;
	};

	/// The mean, then the worst.
	std::array<Cost, 2> costs_;
	logic::SelfTime::Costs shown_;
};

} // namespace gubbins
