#include "modules/redline/panel_costs.h"

#include <cmath>
#include <string_view>

#include "core/gubbins_host.h"
#include "core/logic/value_format.h"

namespace gubbins {

namespace {

constexpr std::size_t MEAN = 0;
constexpr std::size_t WORST = 1;
/// The widest cost that they make room for.
constexpr std::string_view WIDEST = "88.888 ms";
constexpr int PRECISION = 3;
constexpr double USEC_PER_MS = 1000.0;

float value_room(const PanelCosts::Wear &wear) {
	return std::ceil(wear.figure.value_width(WIDEST));
}

} // namespace

void PanelCosts::create(draw::GlyphBatch &text) {
	for (Cost &cost : costs_) {
		cost.label.create(text);
		cost.value.create(text);
	}
}

void PanelCosts::name(const GubbinsHost &host, draw::ShapedTexts &texts, const draw::TextStyle &style) {
	costs_[MEAN].word = host.translate("mean");
	costs_[WORST].word = host.translate("worst");
	for (Cost &cost : costs_) {
		cost.word_width = std::ceil(texts.shape(cost.word, style).width);
	}
}

float PanelCosts::width(const Wear &wear) const {
	float width = 0.0f;
	for (const Cost &cost : costs_) {
		width += wear.gap + cost.word_width + wear.gap + value_room(wear);
	}
	return width;
}

std::int64_t PanelCosts::place(const godot::Vector2 &end, const Wear &wear) {
	const std::array<godot::Color, 2> colours{ wear.mean, wear.worst };
	std::int64_t written = 0;
	float right = end.x;
	// From the right edge to the left, so that the words stand still beside their values.
	for (std::size_t index = costs_.size(); index-- > 0;) {
		Cost &cost = costs_[index];
		right -= value_room(wear);
		cost.value.move_to(godot::Vector2(right, end.y + wear.figure_down));
		written += cost.label.show_text(cost.word, colours[index], wear.label) ? 1 : 0;
		right -= wear.gap + cost.word_width;
		cost.label.move_to(godot::Vector2(right, end.y + wear.label_down));
		right -= wear.gap;
	}
	return written;
}

std::int64_t PanelCosts::show(const logic::SelfTime::Costs &costs, const Wear &wear) {
	shown_ = costs;
	const std::array<double, 2> usec{ costs.mean_usec, costs.worst_usec };
	std::int64_t written = 0;
	for (std::size_t index = 0; index < costs_.size(); ++index) {
		written += costs_[index].value.show_value(usec[index] / USEC_PER_MS, logic::ValueUnit::MILLISECONDS, PRECISION, wear.quiet, wear.quiet, wear.figure, value_room(wear)) ? 1 : 0;
	}
	return written;
}

godot::Dictionary PanelCosts::words() const {
	godot::Dictionary words;
	for (const Cost &cost : costs_) {
		words[cost.word] = cost.label.colour();
	}
	return words;
}

std::int64_t PanelCosts::item_count() const {
	std::int64_t count = 0;
	for (const Cost &cost : costs_) {
		count += (cost.label.owns_item() ? 1 : 0) + (cost.value.owns_item() ? 1 : 0);
	}
	return count;
}

} // namespace gubbins
