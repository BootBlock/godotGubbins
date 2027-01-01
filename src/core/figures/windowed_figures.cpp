#include "core/figures/windowed_figures.h"

#include <limits>
#include <memory>
#include <utility>

#include "core/figures/figure_family.h"
#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"

namespace gubbins {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

} // namespace

WindowedFigures::Reading WindowedFigures::reading_of(const Figure &figure) {
	switch (figure.source) {
		case FigureSource::SAMPLER:
			return figure.statistic == Statistic::MEAN || figure.statistic == Statistic::LAST ? Reading::FRAME_MEAN :
																							   Reading::AT_END;
		case FigureSource::FRAMES_PER_SECOND:
			return Reading::FRAMES_PER_SECOND;
		case FigureSource::RENDER_GPU:
		case FigureSource::RENDER_CPU:
			return Reading::SAMPLED_MEAN;
		case FigureSource::SOURCE_ROW:
			return figure.unit == logic::ValueUnit::MILLISECONDS ? Reading::SAMPLED_MEAN : Reading::AT_END;
		default:
			return Reading::AT_END;
	}
}

std::optional<std::uint32_t> WindowedFigures::resolve(std::string_view id) {
	std::size_t free = slots_.size();
	for (std::size_t index = 0; index < slots_.size(); ++index) {
		if (slots_[index].users == 0) {
			free = index;
		} else if (slots_[index].id == id) {
			++slots_[index].users;
			return static_cast<std::uint32_t>(index);
		}
	}
	std::optional<Figure> figure = resolve_figure(id, *host_.ptr());
	if (!figure.has_value() || figure->kind != FigureKind::VALUE) {
		return std::nullopt;
	}
	if (free == slots_.size()) {
		slots_.emplace_back();
	}
	Slot &slot = slots_[free];
	slot = Slot();
	slot.id = std::string(id);
	slot.reading = reading_of(*figure);
	slot.figure = std::move(*figure);
	slot.users = 1;
	return static_cast<std::uint32_t>(free);
}

void WindowedFigures::drop(std::uint32_t slot) {
	if (--slots_[slot].users == 0) {
		slots_[slot] = Slot();
	}
}

void WindowedFigures::clear() {
	hold_.release();
	hold_.begin();
	slots_.clear();
}

void WindowedFigures::hold() {
	const bool starts = !hold_.holding();
	hold_.begin();
	for (const Slot &slot : slots_) {
		if (slot.users > 0) {
			hold_.need(slot.figure, *host_.ptr());
		}
	}
	const bool had_sampler = hold_.sampler() != nullptr;
	hold_.keep_same_feeds();
	hold_.hold(main_viewport());
	if (starts) {
		sample_clock_.reset();
		start_window();
	} else if (!had_sampler && hold_.sampler() != nullptr) {
		mark_ = hold_.sampler()->totals();
	}
}

void WindowedFigures::start_window() {
	if (const GubbinsSampler *sampler = hold_.sampler()) {
		mark_ = sampler->totals();
	}
	for (Slot &slot : slots_) {
		slot.sum = 0.0;
		slot.samples = 0;
	}
}

bool WindowedFigures::tick(std::int64_t now_usec) {
	if (!hold_.holding() || !sample_clock_.due(now_usec)) {
		return false;
	}
	// The sources first, so a feed that reads their rows reads this sample's.
	for (const godot::Ref<GubbinsSource> &source : hold_.sources()) {
		source->poll(now_usec);
	}
	const FigureContext reading = hold_.context();
	for (Slot &slot : slots_) {
		if (slot.reading != Reading::SAMPLED_MEAN || slot.users == 0) {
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
	return true;
}

void WindowedFigures::read(std::span<double> values) {
	const FigureContext reading = hold_.context();
	logic::FrameParts means;
	const bool timed = reading.sampler != nullptr && reading.sampler->totals().means_since(mark_, means);
	for (std::size_t index = 0; index < slots_.size() && index < values.size(); ++index) {
		const Slot &slot = slots_[index];
		if (slot.users == 0) {
			values[index] = NOT_MEASURED;
			continue;
		}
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
