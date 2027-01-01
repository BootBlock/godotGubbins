#include "core/draw/shaped_texts.h"

#include <bit>
#include <utility>

#include <godot_cpp/classes/text_server_manager.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/logic/id_set.h"

namespace gubbins::draw {

namespace {

/// The lines of a text that is cut, which tell its key from that of a text that is wrapped.
constexpr std::size_t CUT_LINES = 0;

} // namespace

std::size_t ShapedTexts::KeyHash::operator()(const TextKey &key) const {
	return static_cast<std::size_t>(logic::mixed_bits((key.style << 32U) ^ static_cast<std::uint64_t>(key.text.hash())));
}

std::size_t ShapedTexts::KeyHash::operator()(const FitKey &key) const {
	const std::uint64_t fit = (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(key.width)) << 32U) ^
			(static_cast<std::uint64_t>(key.lines) << 1U) ^ static_cast<std::uint64_t>(key.end);
	return (*this)(key.text) ^ static_cast<std::size_t>(logic::mixed_bits(fit));
}

std::size_t ShapedTexts::KeyHash::operator()(const GlyphKey &key) const {
	const std::uint64_t place = (static_cast<std::uint64_t>(key.size) << 32U) ^ static_cast<std::uint64_t>(key.index) ^ (key.style << 48U);
	return static_cast<std::size_t>(logic::mixed_bits(logic::mixed_bits(static_cast<std::uint64_t>(key.font.get_id())) ^ place));
}

const std::optional<GlyphImage> &ShapedTexts::glyph(const godot::Ref<godot::TextServer> &server, const GlyphKey &key) {
	if (const std::optional<GlyphImage> *held = glyphs_.find(key); held != nullptr) {
		return *held;
	}
	GlyphImage image;
	const bool drawn = look_up_glyph(server, key.font, key.size, key.index, pages_, image);
	return glyphs_.insert(key, drawn ? std::optional<GlyphImage>(image) : std::nullopt);
}

bool ShapedTexts::place_glyphs(const godot::TextLine &line, std::uint64_t style, std::vector<GlyphQuad> &quads) {
	const godot::Ref<godot::TextServer> server = godot::TextServerManager::get_singleton()->get_primary_interface();
	const godot::TypedArray<godot::Dictionary> glyphs = server->shaped_text_get_glyphs(line.get_rid());
	quads.reserve(static_cast<std::size_t>(glyphs.size()));
	// As `TextLine::draw` and the text server draw a line: the pen starts on the baseline and moves by each glyph's
	// advance, each repeat of a glyph drawn again.
	godot::Vector2 pen(0.0f, line.get_line_ascent());
	for (std::int64_t index = 0; index < glyphs.size(); ++index) {
		const godot::Dictionary glyph = glyphs[index];
		const godot::RID font = glyph["font_rid"];
		const auto flags = static_cast<std::uint64_t>(glyph["flags"]);
		const auto repeat = static_cast<std::int64_t>(glyph["repeat"]);
		const auto advance = static_cast<float>(glyph["advance"]);
		const godot::Vector2 offset = glyph["offset"];
		GlyphImage image;
		if (font.is_valid()) {
			const std::optional<GlyphImage> &held = this->glyph(server,
					{ style, font, static_cast<std::int32_t>(static_cast<std::int64_t>(glyph["font_size"])), static_cast<std::int64_t>(glyph["index"]) });
			if (!held.has_value()) {
				return false;
			}
			image = *held;
		} else if ((flags & (godot::TextServer::GRAPHEME_IS_VIRTUAL | godot::TextServer::GRAPHEME_IS_EMBEDDED_OBJECT)) == 0) {
			// No font has it: the text server draws its code in a box, which only it can.
			return false;
		}
		for (std::int64_t time = 0; time < repeat; ++time) {
			if (image.texture.is_valid()) {
				quads.push_back(GlyphQuad{ image.texture, pen + offset + image.offset, image.size, image.source, image.coloured });
			}
			pen.x += advance;
		}
	}
	return true;
}

const ShapedText &ShapedTexts::shape(const godot::String &text, const TextStyle &style) {
	TextKey key{ text, style.revision };
	if (const ShapedText *held = texts_.find(key); held != nullptr) {
		return *held;
	}
	ShapedText shaped;
	godot::Ref<godot::TextLine> line;
	line.instantiate();
	line->add_string(text, style.font, style.size);
	shaped.width = line->get_line_width();
	if (!place_glyphs(*line.ptr(), style.revision, shaped.glyphs)) {
		shaped.glyphs.clear();
		shaped.line = line;
	}
	return texts_.insert(std::move(key), std::move(shaped));
}

bool ShapedTexts::holds(const godot::String &text, const TextStyle &style) {
	return texts_.find({ text, style.revision }) != nullptr;
}

const godot::String &ShapedTexts::cut(const godot::String &text, const TextStyle &style, float width, Cut end) {
	FitKey key = fit_key(text, style, width, end, CUT_LINES);
	if (const std::vector<godot::String> *held = fits_.find(key); held != nullptr) {
		return held->front();
	}
	// A text that fits is shown next, so its shape is kept too.
	godot::String fitted = shape(text, style).width <= width ? text : cut_to_width(text, style, width, end);
	return fits_.insert(std::move(key), { std::move(fitted) }).front();
}

const std::vector<godot::String> &ShapedTexts::wrap(const godot::String &text, const TextStyle &style, float width, std::size_t most) {
	FitKey key = fit_key(text, style, width, Cut::END, most);
	if (const std::vector<godot::String> *held = fits_.find(key); held != nullptr) {
		return *held;
	}
	return fits_.insert(std::move(key), wrap_to_width(text, style, width, most));
}

bool ShapedTexts::prepare(const godot::String &text, const TextStyle &style, float width, Cut end) {
	if (!holds(text, style)) {
		shape(text, style);
		return false;
	}
	if (fits_.find(fit_key(text, style, width, end, CUT_LINES)) == nullptr) {
		// A text that fits needs no measuring.
		const bool whole = shape(text, style).width <= width;
		cut(text, style, width, end);
		return whole;
	}
	return prepare_each({ cut(text, style, width, end) }, style);
}

bool ShapedTexts::prepare_wrapped(const godot::String &text, const TextStyle &style, float width, std::size_t most) {
	if (fits_.find(fit_key(text, style, width, Cut::END, most)) == nullptr) {
		wrap(text, style, width, most);
		return false;
	}
	return prepare_each(wrap(text, style, width, most), style);
}

bool ShapedTexts::prepare_each(const std::vector<godot::String> &texts, const TextStyle &style) {
	for (const godot::String &text : texts) {
		if (!holds(text, style)) {
			shape(text, style);
			return false;
		}
	}
	return true;
}

} // namespace gubbins::draw
