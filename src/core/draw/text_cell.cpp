#include "core/draw/text_cell.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace gubbins::draw {

void TextCell::Reservation::release_all() {
	if (batch != nullptr) {
		for (const GlyphBatch::Span &span : spans) {
			batch->release(span);
		}
	}
	spans.clear();
}

void TextCell::create(GlyphBatch &batch) {
	reservation_ = Reservation{};
	reservation_.batch = &batch;
	item_.reset();
	// A value's glyphs are placed again at every change: sized once, the list never allocates for one.
	placed_.reserve(logic::MAX_FORMATTED);
	key_ = NOTHING;
	shaped_ = false;
}

bool TextCell::show_value(double value, logic::ValueUnit unit, std::int32_t precision, const godot::Color &colour,
		const godot::Color &unit_colour, const TextStyle &style, float right) {
	const std::int64_t key = logic::quantise(value, unit, precision);
	const bool restyled = !shaped_ || style.revision != style_revision_;
	if (key == key_ && !restyled) {
		if (colour != colour_ || unit_colour != unit_colour_ || right - width_ != x_) {
			colour_ = colour;
			unit_colour_ = unit_colour;
			x_ = right - width_;
			redraw();
		}
		return false;
	}
	std::array<char, logic::MAX_FORMATTED> written{};
	const std::size_t length = logic::format(key, unit, precision, written.data(), written.size());
	key_ = key;
	const bool by_glyphs = style.glyphs.complete();
	if (by_glyphs) {
		const std::string_view text(written.data(), length);
		width_ = style.glyphs.width(text);
		text_ = godot::String();
		by_glyphs_ = true;
		style_revision_ = style.revision;
		shaped_ = true;
		place_value(text, style);
	} else {
		shape_value(godot::String::utf8(written.data(), static_cast<int64_t>(length)), style);
	}
	colour_ = colour;
	unit_colour_ = unit_colour;
	x_ = right - width_;
	draw_as(by_glyphs, true, restyled);
	return true;
}

bool TextCell::show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style) {
	ERR_FAIL_COND_V(!created(), false);
	const bool restyled = !shaped_ || style.revision != style_revision_;
	const bool reshape = restyled || by_glyphs_ || text != text_;
	if (reshape) {
		place_text(text, style);
	}
	if (reshape || colour != colour_ || x_ != 0.0f) {
		colour_ = colour;
		x_ = 0.0f;
		if (reshape) {
			draw_as(line_.is_null(), false, restyled);
		} else {
			redraw();
		}
	}
	return reshape;
}

void TextCell::set_colour(const godot::Color &colour) {
	if (colour == colour_) {
		return;
	}
	colour_ = colour;
	if (shaped_) {
		redraw();
	}
}

void TextCell::move_to(const godot::Vector2 &position) {
	if (position == position_) {
		return;
	}
	position_ = position;
	if (batched_) {
		redraw();
	} else {
		item_.move_to(position_);
	}
}

void TextCell::set_visible(bool visible) {
	if (visible == visible_) {
		return;
	}
	visible_ = visible;
	if (batched_) {
		redraw();
	} else {
		item_.set_visible(visible_);
	}
}

void TextCell::shape_value(const godot::String &text, const TextStyle &style) {
	if (value_line_.is_null()) {
		value_line_.instantiate();
	}
	value_line_->clear();
	value_line_->add_string(text, style.font, style.size);
	line_ = value_line_;
	text_ = text;
	by_glyphs_ = false;
	width_ = line_->get_line_width();
	style_revision_ = style.revision;
	shaped_ = true;
}

void TextCell::place_value(std::string_view text, const TextStyle &style) {
	placed_.clear();
	float pen = 0.0f;
	// Everything after the separator is the unit ("ms" of "16.67 ms").
	bool unit = false;
	for (const char character : text) {
		unit = unit || character == UNIT_SEPARATOR;
		const GlyphImage &glyph = style.glyphs.glyph(character);
		if (glyph.texture.is_valid()) {
			const godot::Vector2 at(pen + glyph.offset.x, style.glyphs.ascent() + glyph.offset.y);
			placed_.push_back(Placed{ { glyph.texture, at, glyph.size, glyph.source, glyph.coloured }, 0, unit });
		}
		pen += glyph.advance;
	}
}

void TextCell::place_text(const godot::String &text, const TextStyle &style) {
	const ShapedText &shaped = reservation_.batch->texts().shape(text, style);
	placed_.clear();
	for (const GlyphQuad &glyph : shaped.glyphs) {
		placed_.push_back(Placed{ glyph });
	}
	line_ = shaped.line;
	key_ = NOTHING;
	text_ = text;
	by_glyphs_ = false;
	width_ = shaped.width;
	style_revision_ = style.revision;
	shaped_ = true;
}

void TextCell::draw_as(bool batched, bool value, bool restyled) {
	if (!created()) {
		batched_ = batched;
		return;
	}
	if (batched) {
		item_.reset();
		reserve_spans(value, restyled);
	} else {
		reservation_.release_all();
		placed_.clear();
		if (!item_.exists()) {
			item_.create(reservation_.batch->parent());
			item_.move_to(position_);
			item_.set_visible(visible_);
		}
	}
	batched_ = batched;
	redraw();
}

void TextCell::reserve_spans(bool value, bool restyled) {
	GlyphBatch &batch = *reservation_.batch;
	std::vector<GlyphBatch::Span> &spans = reservation_.spans;
	if (restyled) {
		// The old style's textures are not the new one's: a span kept in one would keep its layer drawn for nothing.
		reservation_.release_all();
	}
	for (auto glyph = placed_.begin(); glyph != placed_.end(); ++glyph) {
		const godot::RID &texture = glyph->texture;
		const auto uses = [&texture](const Placed &other) { return other.texture == texture; };
		if (std::any_of(placed_.begin(), glyph, uses)) {
			continue;
		}
		const auto needed = value ? static_cast<std::uint32_t>(logic::MAX_FORMATTED) :
									static_cast<std::uint32_t>(std::count_if(glyph, placed_.end(), uses));
		const auto held = std::find_if(spans.begin(), spans.end(),
				[&batch, &texture](const GlyphBatch::Span &span) { return batch.texture_of(span) == texture; });
		std::uint32_t layer = 0;
		if (held != spans.end() && held->slots.count >= needed) {
			layer = held->layer;
		} else {
			// Reserved before the old span is given back, so the layer never empties (and is never taken for
			// another texture) in between.
			const GlyphBatch::Span grown = batch.reserve(texture, needed);
			if (held != spans.end()) {
				batch.release(*held);
				*held = grown;
			} else {
				spans.push_back(grown);
			}
			layer = grown.layer;
		}
		for (auto other = glyph; other != placed_.end(); ++other) {
			if (uses(*other)) {
				other->layer = layer;
			}
		}
	}
	if (!value) {
		std::erase_if(spans, [this, &batch](const GlyphBatch::Span &span) {
			const bool used = std::any_of(placed_.begin(), placed_.end(),
					[&span](const Placed &glyph) { return glyph.layer == span.layer; });
			if (!used) {
				batch.release(span);
			}
			return !used;
		});
	}
}

void TextCell::redraw() {
	if (!created()) {
		return;
	}
	if (!batched_) {
		godot::RenderingServer::get_singleton()->canvas_item_clear(item_.rid());
		line_->draw(item_.rid(), godot::Vector2(x_, 0.0f), colour_);
		return;
	}
	GlyphBatch &batch = *reservation_.batch;
	// A colour glyph keeps its own colours and takes the text's alpha, as the text server draws it.
	const std::array<float, 4> tint{ colour_.r, colour_.g, colour_.b, colour_.a };
	const std::array<float, 4> unit_tint{ unit_colour_.r, unit_colour_.g, unit_colour_.b, unit_colour_.a };
	const std::array<float, 4> own{ 1.0f, 1.0f, 1.0f, colour_.a };
	for (const GlyphBatch::Span &span : reservation_.spans) {
		std::uint32_t slot = 0;
		for (const Placed &glyph : placed_) {
			if (!visible_ || glyph.layer != span.layer) {
				continue;
			}
			// Snapped to whole pixels from the cell's place, as the text server draws text that is not
			// subpixel-positioned.
			logic::Quad quad;
			quad.x = position_.x + std::floor(x_ + glyph.at.x);
			quad.y = position_.y + std::floor(glyph.at.y);
			quad.width = glyph.size.x;
			quad.height = glyph.size.y;
			quad.colour = glyph.coloured ? own : (glyph.unit ? unit_tint : tint);
			quad.source_x = glyph.source.position.x;
			quad.source_y = glyph.source.position.y;
			quad.source_width = glyph.source.size.x;
			quad.source_height = glyph.source.size.y;
			batch.write(span, slot++, quad);
		}
		batch.clear(span, slot);
	}
}

} // namespace gubbins::draw
