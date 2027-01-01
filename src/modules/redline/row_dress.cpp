#include "modules/redline/row_dress.h"

#include <algorithm>
#include <cmath>

namespace gubbins {

namespace {

/// The most of a card's width that the bar beside its figure takes.
constexpr float METER_SHARE = 0.34f;

/// From the top of a row `pitch` tall to the top of a line of text centred in it.
float centred(float pitch, float line) {
	return std::floor(std::max(0.0f, pitch - line) * 0.5f);
}

} // namespace

float RowDress::height(FigureKind kind, std::int32_t table_lines) const {
	const float lines = row_pitch * static_cast<float>(table_lines);
	// What follows a heading or a graph on a line is a row whose text sits its inset into it: the space counts it.
	const float gap = cards ? below : std::max(0.0f, below - centred(row_pitch, label_line));
	if (kind == FigureKind::HEADING) {
		return heading_line + gap;
	}
	if (!cards) {
		switch (kind) {
			case FigureKind::GRAPH:
				return row_pitch + graph_height + gap;
			case FigureKind::TABLE:
				return lines;
			default:
				return row_pitch;
		}
	}
	const float inset = card_inset.y * 2.0f;
	switch (kind) {
		case FigureKind::GRAPH:
			return inset + card_label_line + below + graph_height;
		case FigureKind::TABLE:
			return inset + lines;
		default:
			return inset + card_label_line + card_value_line;
	}
}

RowDress::Places RowDress::places(FigureKind kind, const godot::Rect2 &rect, CardForm form, float value_room) const {
	Places places;
	if (!in_card(kind)) {
		const float width = rect.size.x;
		places.label = rect.position + godot::Vector2(0.0f, kind == FigureKind::HEADING ? 0.0f : centred(row_pitch, label_line));
		places.label_width = width;
		places.value = rect.position + godot::Vector2(0.0f, centred(row_pitch, value_line));
		places.value_width = width;
		places.graph = godot::Rect2(rect.position + godot::Vector2(0.0f, row_pitch), godot::Vector2(width, graph_height));
		places.table = rect;
		return places;
	}
	const godot::Rect2 inner(rect.position + card_inset, (rect.size - card_inset * 2.0f).max(godot::Vector2()));
	places.label = inner.position;
	places.label_width = inner.size.x;
	if (form == CardForm::LINE) {
		places.label.y += centred(card_value_line, card_label_line);
		places.value = inner.position;
		places.value_width = inner.size.x;
		places.meter = godot::Rect2(inner.get_end().x - value_room - part_gap - meter_width,
				inner.position.y + centred(card_value_line, meter_height), meter_width, meter_height);
		return places;
	}
	places.value_at_right = false;
	places.value = inner.position + godot::Vector2(0.0f, card_label_line);
	places.value_width = inner.size.x;
	places.graph = godot::Rect2(inner.position + godot::Vector2(0.0f, card_label_line + below),
			godot::Vector2(inner.size.x, graph_height));
	places.table = inner;
	const float meter = std::min(meter_width, inner.size.x * METER_SHARE);
	places.meter = godot::Rect2(inner.get_end().x - meter,
			places.value.y + std::floor((card_value_line - meter_height) * 0.5f), meter, meter_height);
	return places;
}

} // namespace gubbins
