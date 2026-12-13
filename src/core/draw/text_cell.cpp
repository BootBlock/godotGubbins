#include "core/draw/text_cell.h"

#include <array>
#include <cstddef>

#include <godot_cpp/classes/rendering_server.hpp>

namespace gubbins::draw {

void TextCell::create(const godot::RID &parent) {
	item_.create(parent);
	key_ = NOTHING;
	shaped_ = false;
}

void TextCell::reset() {
	item_.reset();
	line_.unref();
	key_ = NOTHING;
	text_ = godot::String();
	shaped_ = false;
}

bool TextCell::show_value(double value, logic::ValueUnit unit, std::int32_t precision, const godot::Color &colour,
		const TextStyle &style, float right) {
	const std::int64_t key = logic::quantise(value, unit, precision);
	const bool restyled = !shaped_ || style.revision != style_revision_;
	if (key == key_ && !restyled) {
		if (colour != colour_ || right - width() != x_) {
			record(colour, right - width());
		}
		return false;
	}
	std::array<char, logic::MAX_FORMATTED> written{};
	const std::size_t length = logic::format(key, unit, precision, written.data(), written.size());
	key_ = key;
	shape(godot::String::utf8(written.data(), static_cast<int64_t>(length)), style);
	record(colour, right - width());
	return true;
}

bool TextCell::show_text(const godot::String &text, const godot::Color &colour, const TextStyle &style) {
	const bool reshape = !shaped_ || style.revision != style_revision_ || text != text_;
	if (reshape) {
		key_ = NOTHING;
		shape(text, style);
	}
	if (reshape || colour != colour_ || x_ != 0.0f) {
		record(colour, 0.0f);
	}
	return reshape;
}

void TextCell::shape(const godot::String &text, const TextStyle &style) {
	if (line_.is_null()) {
		line_.instantiate();
	}
	line_->clear();
	line_->add_string(text, style.font, style.size);
	text_ = text;
	style_revision_ = style.revision;
	shaped_ = true;
}

void TextCell::record(const godot::Color &colour, float x) {
	colour_ = colour;
	x_ = x;
	if (!item_.exists()) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(item_.rid());
	line_->draw(item_.rid(), godot::Vector2(x, 0.0f), colour);
}

float TextCell::width() const {
	return shaped_ ? line_->get_line_width() : 0.0f;
}

float TextCell::line_height() const {
	return shaped_ ? static_cast<float>(line_->get_size().y) : 0.0f;
}

} // namespace gubbins::draw
