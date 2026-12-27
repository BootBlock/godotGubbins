#include "core/draw/text_cell.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace gubbins::draw {

namespace {

/// A revision no style has had: every style's revisions come from one count, so a cell never takes one style's for
/// another's.
std::uint64_t next_style_revision() {
	static std::uint64_t last = 0;
	return ++last;
}

} // namespace

void TextStyle::set(const godot::Ref<godot::Font> &next_font, std::int32_t next_size) {
	font = next_font;
	size = next_size;
	glyphs.clear();
	revision = next_style_revision();
}

void TextStyle::set_figures(const godot::Ref<godot::Font> &next_font, std::int32_t next_size,
		const godot::Ref<godot::Font> &unit_font, float unit_gap) {
	font = next_font;
	size = next_size;
	glyphs.build(font, unit_font, size, unit_gap);
	revision = next_style_revision();
}

float TextStyle::line_height() const {
	return font.is_valid() ? static_cast<float>(font->get_height(size)) : 0.0f;
}

float TextStyle::value_width(std::string_view text) const {
	if (glyphs.complete()) {
		return glyphs.width(text);
	}
	if (font.is_null()) {
		return 0.0f;
	}
	const godot::String shown = godot::String::utf8(text.data(), static_cast<int64_t>(text.size()));
	return static_cast<float>(font->get_string_size(shown, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, size).x);
}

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
		shape(godot::String::utf8(written.data(), static_cast<int64_t>(length)), style);
	}
	colour_ = colour;
	unit_colour_ = unit_colour;
	x_ = right - width_;
	draw_as(by_glyphs, true, restyled);
	return true;
}

bool TextCell::show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style) {
	const bool restyled = !shaped_ || style.revision != style_revision_;
	const bool reshape = restyled || by_glyphs_ || text != text_;
	if (reshape) {
		key_ = NOTHING;
		shape(text, style);
	}
	if (reshape || colour != colour_ || x_ != 0.0f) {
		colour_ = colour;
		x_ = 0.0f;
		if (reshape) {
			draw_as(place_line(), false, restyled);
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

void TextCell::shape(const godot::String &text, const TextStyle &style) {
	if (line_.is_null()) {
		line_.instantiate();
	}
	line_->clear();
	line_->add_string(text, style.font, style.size);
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
			placed_.push_back(Placed{ glyph.texture, 0, at, glyph.size, glyph.source, glyph.coloured, unit });
		}
		pen += glyph.advance;
	}
}

bool TextCell::place_line() {
	placed_.clear();
	const godot::Ref<godot::TextServer> server = godot::TextServerManager::get_singleton()->get_primary_interface();
	const godot::TypedArray<godot::Dictionary> glyphs = server->shaped_text_get_glyphs(line_->get_rid());
	// As `TextLine::draw` and the text server draw a line: the pen starts on the baseline and moves by each glyph's
	// advance, each repeat of a glyph drawn again.
	godot::Vector2 pen(0.0f, line_->get_line_ascent());
	for (int64_t index = 0; index < glyphs.size(); ++index) {
		const godot::Dictionary glyph = glyphs[index];
		const godot::RID font = glyph["font_rid"];
		const auto flags = static_cast<std::uint64_t>(glyph["flags"]);
		const auto repeat = static_cast<int64_t>(glyph["repeat"]);
		const auto advance = static_cast<float>(glyph["advance"]);
		const godot::Vector2 offset = glyph["offset"];
		GlyphImage image;
		if (font.is_valid()) {
			if (!look_up_glyph(server, font, static_cast<std::int32_t>(static_cast<int64_t>(glyph["font_size"])),
						static_cast<int64_t>(glyph["index"]), image)) {
				return false;
			}
		} else if ((flags & (godot::TextServer::GRAPHEME_IS_VIRTUAL | godot::TextServer::GRAPHEME_IS_EMBEDDED_OBJECT)) ==
				0) {
			// No font has it: the text server draws its code in a box, which only it can.
			return false;
		}
		for (int64_t time = 0; time < repeat; ++time) {
			if (image.texture.is_valid()) {
				placed_.push_back(Placed{ image.texture, 0, pen + offset + image.offset, image.size, image.source,
						image.coloured, false });
			}
			pen.x += advance;
		}
	}
	return true;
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
