#include "modules/redline/board_graph.h"

#include <algorithm>
#include <cmath>
#include <span>

#include "core/gubbins_sampler.h"

namespace gubbins {

namespace {

/// How much higher than its budget an axis always reaches, so the budget and the room above it are in sight.
constexpr float HEADROOM = 1.15f;

/// The largest stacked sum of `frame`'s series over the samples they hold.
float stacked_peak(const draw::GraphFrame &frame) {
	if (frame.series_count == 0) {
		return 0.0f;
	}
	std::size_t held = frame.series[0]->count();
	for (std::size_t series = 1; series < frame.series_count; ++series) {
		held = std::min(held, frame.series[series]->count());
	}
	float peak = 0.0f;
	for (std::size_t index = 0; index < held; ++index) {
		float sum = 0.0f;
		for (std::size_t series = 0; series < frame.series_count; ++series) {
			const logic::FixedRing &ring = *frame.series[series];
			const float value = ring.at(ring.count() - held + index);
			sum += std::isnan(value) ? 0.0f : value;
		}
		peak = std::max(peak, sum);
	}
	return peak;
}

} // namespace

void BoardGraph::create(draw::GlyphBatch &text, double budget) {
	budget_ = std::isfinite(budget) && budget > 0.0 ? static_cast<float>(budget) : 0.0f;
	scale_.set_floor(budget_ > 0.0f ? budget_ * HEADROOM : 1.0f);
	for (draw::TextCell &label : labels_) {
		label.create(text);
	}
}

void BoardGraph::attach(const godot::RID &parent, std::int32_t draw_index, draw::GraphMaterial &material,
		std::uint32_t layer) {
	strip_.create(parent, draw_index, material, layer);
}

bool BoardGraph::draw(const Figure &figure, const GubbinsSampler &sampler, const HitchMarks *hitches, bool smooth) {
	draw::GraphFrame frame;
	for (std::uint32_t part = 0; part < GubbinsSampler::PART_MAX && frame.series_count < frame.series.size(); ++part) {
		if ((figure.series & (1u << part)) != 0) {
			frame.series[frame.series_count++] = &sampler.history(static_cast<GubbinsSampler::Part>(part));
		}
	}
	const bool new_top = scale_.update(stacked_peak(frame)) != guides_top_;
	mark_hitches(sampler, hitches, frame.series_count > 0 ? frame.series[0]->count() : 0);
	frame.marks = mark_ago_;
	frame.whole = &sampler.history(GubbinsSampler::PART_FRAME);
	longest_mark_ms_ = 0.0f;
	for (const std::uint32_t ago : frame.marks) {
		longest_mark_ms_ = std::max(longest_mark_ms_, draw::whole_of(frame, ago));
	}
	frame.newest = sampler.frame_number();
	frame.smooth = smooth;
	strip_.draw(frame);
	return new_top;
}

void BoardGraph::choose_guides(logic::ValueUnit unit, const Wear &wear) {
	std::array<float, logic::GraphScale::MAX_GRID_LINES> nice{};
	const std::size_t steps = scale_.grid_lines(nice.data(), nice.size());
	// A graph of times takes its grid from the frame rates a player knows (8.3, 16.7, 33.3 ms); any other its axis's
	// own steps.
	const std::span<const float> preferred = unit == logic::ValueUnit::MILLISECONDS ?
			std::span<const float>(draw::FRAME_TIME_GUIDES) :
			std::span<const float>();
	unit_ = unit;
	guides_top_ = scale_.top();
	guides_ = draw::choose_guides(guides_top_, budget_, area_.size.y, wear.scale.line_height(), preferred,
			std::span<const float>(nice.data(), steps));
	strip_.set_guides(guides_);
}

std::int64_t BoardGraph::show_top(float top, const Wear &wear) {
	shown_top_ = top;
	strip_.set_top(top);
	return place_guides(wear);
}

std::int64_t BoardGraph::place(const godot::Rect2 &area, bool in_view, const Wear &wear) {
	in_view_ = in_view;
	strip_.set_visible(in_view);
	if (in_view) {
		area_ = area;
		plot_ = godot::Rect2(area.position, godot::Vector2(std::max(1.0f, area.size.x - wear.gutter), area.size.y));
		strip_.move_to(plot_.position);
		strip_.set_size(plot_.size);
	}
	return place_guides(wear);
}

std::int64_t BoardGraph::place_guides(const Wear &wear) {
	// The budget's line first, so where two labels would meet it keeps its label and the grid line loses its own.
	constexpr std::size_t LINES = draw::GraphGuides::MAX_GRID + 1;
	std::array<float, LINES> values{};
	std::array<float, LINES> line_y{};
	std::array<float, LINES> label_y{};
	std::array<bool, LINES> shown{};
	for (std::size_t order = 0; order < LINES; ++order) {
		const float value =
				order == 0 ? guides_.budget : (order - 1 < guides_.count ? guides_.grid[order - 1] : 0.0f);
		const float at = shown_top_ > 0.0f ? area_.size.y - value / shown_top_ * area_.size.y : 0.0f;
		values[order] = value;
		line_y[order] = at;
		shown[order] = in_view_ && value > 0.0f && at >= 0.0f && at <= area_.size.y;
	}
	draw::place_guide_labels(line_y, label_y, shown, area_.size.y, wear.scale.line_height());
	std::int64_t written = 0;
	for (std::size_t order = 0; order < LINES; ++order) {
		// The labels are kept grid first, the budget's last.
		draw::TextCell &label = labels_[order == 0 ? draw::GraphGuides::MAX_GRID : order - 1];
		label.set_visible(shown[order]);
		if (!shown[order]) {
			continue;
		}
		// The budget's label takes the colour of its line, so the two read as one, and tells the unit of the axis.
		if (label.show_value(values[order], order == 0 ? unit_ : logic::ValueUnit::NONE, draw::guide_precision(values[order]),
					order == 0 ? wear.budget : wear.muted, wear.muted, wear.scale, area_.size.x)) {
			++written;
		}
		label.move_to(godot::Vector2(area_.position.x, area_.position.y + label_y[order]));
	}
	return written;
}

void BoardGraph::mark_hitches(const GubbinsSampler &sampler, const HitchMarks *hitches, std::size_t held) {
	mark_ago_.clear();
	marks_.clear();
	marks_newest_ = sampler.frame_number();
	// The recorder counts frames by the shared sampler: a board reading another (a test's) marks nothing.
	if (hitches == nullptr || hitches->sampler() != &sampler) {
		return;
	}
	// Sized once for the most the recorder keeps, so a hitch recorded later allocates nothing here.
	mark_ago_.reserve(hitches->most() + 1);
	marks_.reserve(hitches->most() + 1);
	const auto samples = std::min<std::size_t>(held, static_cast<std::size_t>(draw::GraphMaterial::SAMPLES));
	const auto mark = [&](std::int64_t frame) {
		const std::int64_t ago = marks_newest_ - frame;
		if (ago >= 0 && static_cast<std::size_t>(ago) < samples) {
			mark_ago_.push_back(static_cast<std::uint32_t>(ago));
			marks_.push_back(frame);
		}
	};
	for (const std::int64_t frame : hitches->frames()) {
		mark(frame);
	}
	// A hitch is marked as it happens, and not only once the frames after it are recorded.
	if (const std::int64_t open = hitches->open_frame(); open >= 0) {
		mark(open);
	}
}

std::int64_t BoardGraph::item_count() const {
	return (strip_.exists() ? 1 : 0) + std::count_if(labels_.begin(), labels_.end(), [](const draw::TextCell &label) {
		return label.owns_item();
	});
}

std::int64_t BoardGraph::mark_at(const godot::Vector2 &position, float ui_scale) const {
	constexpr float REACH_PX = 3.0f;
	constexpr auto SAMPLES = static_cast<float>(draw::GraphMaterial::SAMPLES);
	const float width = plot_.size.x;
	const float local_x = position.x - area_.position.x;
	if (marks_.empty() || width <= 0.0f || local_x < 0.0f || local_x >= width || position.y < area_.position.y ||
			position.y >= area_.get_end().y) {
		return -1;
	}
	// The sample under the point, as the shader lays them out: `lag` held back, scrolled `scroll` into them.
	const std::int32_t lag = strip_.lag();
	const std::int32_t shown = std::max<std::int32_t>(1, draw::GraphMaterial::SAMPLES - lag);
	const std::int32_t first =
			draw::first_sample_of_column(std::floor(local_x), width, shown, std::clamp(strip_.scroll(), 0, lag));
	const float ago = SAMPLES - 1.0f - static_cast<float>(first);
	const float reach = std::max(1.0f, std::ceil(REACH_PX * ui_scale * static_cast<float>(shown) / width));
	std::int64_t nearest = -1;
	float nearest_by = reach + 1.0f;
	for (const std::int64_t frame : marks_) {
		const float by = std::abs(static_cast<float>(marks_newest_ - frame) - ago);
		if (by <= reach && by < nearest_by) {
			nearest = frame;
			nearest_by = by;
		}
	}
	return nearest;
}

} // namespace gubbins
