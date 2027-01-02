#include "modules/redline/graph_head.h"

#include <cmath>

#include "core/gubbins_host.h"
#include "core/logic/value_format.h"
#include "core/text.h"

namespace gubbins {

namespace {

/// The places of the times of the marks.
constexpr int PRECISION = 1;

std::int64_t told(double ms) {
	return logic::quantise(ms, logic::ValueUnit::MILLISECONDS, PRECISION);
}

} // namespace

void GraphHead::create(draw::GlyphBatch &text, const Figure &figure, const GubbinsHost &host, bool tells_marks) {
	named_ = 0;
	if (figure.series_count() > 1) {
		for (std::int32_t part = 0; part < GubbinsSampler::PART_MAX && named_ < names_.size(); ++part) {
			const auto kind = static_cast<GubbinsSampler::Part>(part);
			if (figure.series_at(kind) < 0) {
				continue;
			}
			Name &name = names_[named_++];
			name.text = part_name(kind, host);
			name.cell.create(text);
		}
	}
	tells_marks_ = tells_marks;
	if (tells_marks_) {
		limit_.create(text);
		longest_.create(text);
	}
}

bool GraphHead::set_marks(double over_ms, double longest_ms) {
	const std::int64_t over = told(over_ms);
	const std::int64_t longest = told(longest_ms);
	if (!tells_marks_ || (over == over_told_ && longest == longest_told_)) {
		return false;
	}
	over_told_ = over;
	longest_told_ = longest;
	over_ms_ = over_ms;
	longest_ms_ = longest_ms;
	return true;
}

std::int64_t GraphHead::place(const Room &room, const Wear &wear, const GubbinsHost &host) {
	std::int64_t written = 0;
	const float taken = place_names(room, wear, written) + wear.gap;
	if (!tells_marks_) {
		return written;
	}
	if (over_told_ <= 0) {
		limit_.set_visible(false);
		longest_.set_visible(false);
		return written;
	}
	written += limit_.show_text(host.translate_filled("marked over {time}", { { "time", time_text(over_ms_, PRECISION) } }), wear.colours[ROLE_TEXT_MUTED], wear.style) ? 1 : 0;
	const float limit_from = std::floor(room.width - limit_.width());
	limit_.move_to(room.at + godot::Vector2(limit_from, 0.0f));
	limit_.set_visible(taken <= limit_from);
	if (longest_told_ <= 0) {
		longest_.set_visible(false);
		return written;
	}
	// In the colour of the marks.
	written += longest_.show_text(host.translate_filled("longest {time}", { { "time", time_text(longest_ms_, PRECISION) } }), wear.colours[ROLE_BAD], wear.style) ? 1 : 0;
	const float longest_from = std::floor(limit_from - wear.gap - longest_.width());
	longest_.move_to(room.at + godot::Vector2(longest_from, 0.0f));
	longest_.set_visible(taken <= longest_from);
	return written;
}

float GraphHead::place_names(const Room &room, const Wear &wear, std::int64_t &written) {
	float end = room.from;
	for (std::size_t index = 0; index < named_; ++index) {
		Name &name = names_[index];
		written += name.cell.show_text(name.text, wear.colours[role_of_series(index)], wear.style) ? 1 : 0;
		const float from = std::ceil(end + wear.gap);
		name.cell.move_to(room.at + godot::Vector2(from, 0.0f));
		end = from + name.cell.width();
	}
	// All of them or none: one name without the others would leave a person to guess whose the other curves are.
	const bool fits = end <= room.width;
	for (std::size_t index = 0; index < named_; ++index) {
		names_[index].cell.set_visible(fits);
	}
	return fits ? end : room.from;
}

float GraphHead::names_width(draw::ShapedTexts &texts, const Wear &wear) const {
	float width = 0.0f;
	for (std::size_t index = 0; index < named_; ++index) {
		width += std::ceil(wear.gap + texts.shape(names_[index].text, wear.style).width + 1.0f);
	}
	return width;
}

void GraphHead::hide() {
	for (std::size_t index = 0; index < named_; ++index) {
		names_[index].cell.set_visible(false);
	}
	if (tells_marks_) {
		limit_.set_visible(false);
		longest_.set_visible(false);
	}
}

godot::String GraphHead::marks_text(const GubbinsHost &host, std::int64_t most) const {
	if (over_told_ <= 0) {
		return {};
	}
	const godot::String limit = host.translate_filled("A frame longer than {time} gets a red mark, with a column up to its whole time or to the top of the graph. Time above the parts is in none of them, for example a wait. The limit follows the frames before. Of long frames in a row, the longest gets the mark, and only the last {count} marks stay.",
			{ { "time", value_text(over_ms_, logic::ValueUnit::MILLISECONDS, PRECISION) }, { "count", godot::String::num_int64(most) } });
	if (longest_told_ <= 0) {
		return limit;
	}
	return limit + godot::String("\n\n") + host.translate_filled("The longest marked frame in this graph took {time}.", { { "time", time_text(longest_ms_, PRECISION) } });
}

void GraphHead::add_words(godot::Dictionary &words) const {
	for (std::size_t index = 0; index < named_; ++index) {
		words[names_[index].text] = names_[index].cell.colour();
	}
}

std::int64_t GraphHead::item_count() const {
	std::int64_t count = (limit_.owns_item() ? 1 : 0) + (longest_.owns_item() ? 1 : 0);
	for (const Name &name : names_) {
		count += name.cell.owns_item() ? 1 : 0;
	}
	return count;
}

} // namespace gubbins
