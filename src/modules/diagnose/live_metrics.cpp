#include "modules/diagnose/live_metrics.h"

#include <limits>

#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"

namespace gubbins {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

} // namespace

std::optional<std::uint32_t> LiveMetrics::resolve(std::string_view id) {
	for (std::size_t index = 0; index < slots_.size(); ++index) {
		if (slots_[index].id == id) {
			return static_cast<std::uint32_t>(index);
		}
	}
	std::optional<Figure> figure = resolve_figure(id, *host_.ptr());
	if (!figure.has_value() || figure->kind != FigureKind::VALUE) {
		return std::nullopt;
	}
	Slot slot;
	slot.id = std::string(id);
	switch (figure->source) {
		case FigureSource::SAMPLER:
			slot.reading = figure->statistic == Statistic::MEAN || figure->statistic == Statistic::LAST ?
					Reading::FRAME_MEAN :
					Reading::AT_END;
			break;
		case FigureSource::FRAMES_PER_SECOND:
			slot.reading = Reading::FRAMES_PER_SECOND;
			break;
		case FigureSource::RENDER_GPU:
		case FigureSource::RENDER_CPU:
			slot.reading = Reading::SAMPLED_MEAN;
			break;
		case FigureSource::SOURCE_ROW:
			slot.reading = figure->unit == logic::ValueUnit::MILLISECONDS ? Reading::SAMPLED_MEAN : Reading::AT_END;
			break;
		default:
			break;
	}
	hold_.need(*figure, *host_.ptr());
	slot.figure = std::move(*figure);
	slots_.push_back(std::move(slot));
	return static_cast<std::uint32_t>(slots_.size() - 1);
}

void LiveMetrics::clear_slots() {
	hold_.release();
	hold_.begin();
	slots_.clear();
}

void LiveMetrics::hold(bool held) {
	if (!held) {
		hold_.release();
		return;
	}
	if (hold_.holding()) {
		return;
	}
	hold_.hold(main_viewport());
	sample_clock_.reset();
	start_window();
}

void LiveMetrics::start_window() {
	if (const GubbinsSampler *sampler = hold_.sampler()) {
		mark_ = sampler->totals();
	}
	for (Slot &slot : slots_) {
		slot.sum = 0.0;
		slot.samples = 0;
	}
}

void LiveMetrics::tick(std::int64_t now_usec) {
	if (!hold_.holding() || !sample_clock_.due(now_usec)) {
		return;
	}
	// The sources first, so a feed that reads their rows reads this sample's.
	for (const godot::Ref<GubbinsSource> &source : hold_.sources()) {
		source->poll(now_usec);
	}
	const FigureContext reading = hold_.context();
	for (Slot &slot : slots_) {
		if (slot.reading != Reading::SAMPLED_MEAN) {
			continue;
		}
		// An unmeasured sample (NAN: a view not measured yet, a source not sampled yet) is no sample.
		const double value = read_figure(slot.figure, reading);
		if (value == value) {
			slot.sum += value;
			++slot.samples;
		}
	}
	for (const std::unique_ptr<FigureFeed> &feed : hold_.feeds()) {
		feed->sample(now_usec, reading, *host_.ptr());
	}
}

void LiveMetrics::read(std::span<double> values, std::int64_t /*now_usec*/) {
	const FigureContext reading = hold_.context();
	logic::FrameParts means;
	const bool timed = reading.sampler != nullptr && reading.sampler->totals().means_since(mark_, means);
	for (std::size_t index = 0; index < slots_.size() && index < values.size(); ++index) {
		const Slot &slot = slots_[index];
		switch (slot.reading) {
			case Reading::FRAME_MEAN:
				values[index] = timed ? GubbinsSampler::part_of(means, slot.figure.part) : NOT_MEASURED;
				break;
			case Reading::FRAMES_PER_SECOND:
				values[index] = timed && means.frame_ms > 0.0 ? 1000.0 / means.frame_ms : NOT_MEASURED;
				break;
			case Reading::SAMPLED_MEAN:
				values[index] = slot.samples > 0 ? slot.sum / static_cast<double>(slot.samples) : NOT_MEASURED;
				break;
			case Reading::AT_END:
				values[index] = read_figure(slot.figure, reading);
				break;
		}
	}
	start_window();
}

} // namespace gubbins
