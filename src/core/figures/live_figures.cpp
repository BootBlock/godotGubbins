#include "core/figures/live_figures.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"
#include "core/text.h"

namespace gubbins {

namespace {

constexpr auto WHOLE_FRAME = static_cast<std::size_t>(logic::SampledPart::FRAME);

} // namespace

godot::PackedStringArray LiveFigures::known_ids() {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	godot::PackedStringArray known;
	for (const godot::String &id : figure_ids()) {
		if (const std::optional<Figure> figure = resolve_figure(utf8_of(id), *host.ptr()); figure.has_value() && figure->kind == FigureKind::VALUE) {
			known.push_back(id);
		}
	}
	return known;
}

std::optional<std::size_t> LiveFigures::part_of(std::uint32_t slot) const {
	const Figure &figure = figures_.figure(slot);
	switch (WindowedFigures::reading_of(figure)) {
		case WindowedFigures::Reading::FRAME_MEAN:
			return static_cast<std::size_t>(figure.part);
		case WindowedFigures::Reading::FRAMES_PER_SECOND:
			return WHOLE_FRAME;
		default:
			return std::nullopt;
	}
}

std::optional<std::uint32_t> LiveFigures::take(std::string_view id) {
	if (figures_.size() == 0) {
		// The game may install its own host after the link opened.
		figures_.set_host(GubbinsHost::get_installed());
	}
	const std::optional<std::uint32_t> slot = figures_.resolve(id);
	if (!slot.has_value()) {
		return std::nullopt;
	}
	is_changed_ = is_changed_ || figures_.size() > values_.size() || std::isnan(values_[*slot]);
	values_.resize(figures_.size(), std::numeric_limits<double>::quiet_NaN());
	histories_.resize(figures_.size());
	needs_.resize(figures_.size(), FigureNeed::NOTHING);
	needs_[*slot] = need_of(figures_.figure(*slot));
	if (const std::optional<std::size_t> part = part_of(*slot)) {
		for (const std::size_t kept : { WHOLE_FRAME, *part }) {
			if (!frames_[kept].has_value()) {
				// All rings have the same frames, so an older one begins again with a new one.
				frames_[kept].emplace(MOST_FRAMES);
				for (std::optional<logic::FixedRing> &ring : frames_) {
					if (ring.has_value()) {
						ring->clear();
					}
				}
			}
		}
	} else if (!histories_[*slot].has_value()) {
		histories_[*slot].emplace(HISTORY_VALUES);
	}
	return slot;
}

void LiveFigures::let_go(std::uint32_t slot) {
	figures_.drop(slot);
	if (figures_.id(slot).empty()) {
		is_changed_ = true;
		histories_[slot].reset();
		needs_[slot] = FigureNeed::NOTHING;
		values_[slot] = std::numeric_limits<double>::quiet_NaN();
	}
}

void LiveFigures::apply() {
	if (!std::exchange(is_changed_, false)) {
		return;
	}
	bool is_needed = false;
	bool needs_frames = false;
	for (std::uint32_t slot = 0; slot < figures_.size(); ++slot) {
		const bool is_taken = !figures_.id(slot).empty();
		is_needed = is_needed || is_taken;
		needs_frames = needs_frames || (is_taken && part_of(slot).has_value());
	}
	if (!needs_frames) {
		frames_.fill(std::nullopt);
	}
	if (is_needed) {
		figures_.hold();
	} else {
		// A reader that lives as long as the program keeps no object of the engine.
		figures_.clear();
		figures_.set_host({});
		figures_.set_probes({});
		values_.clear();
		histories_.clear();
		needs_.clear();
	}
}

void LiveFigures::hide_undrawn() {
	const bool is_wanted = std::any_of(needs_.begin(), needs_.end(), [](FigureNeed need) { return need != FigureNeed::NOTHING; });
	undrawn_ = is_wanted ? undrawn_now() : std::nullopt;
	for (std::uint32_t slot = 0; undrawn_.has_value() && slot < needs_.size(); ++slot) {
		if (why_not_drawn(slot).has_value()) {
			values_[slot] = std::numeric_limits<double>::quiet_NaN();
		}
	}
}

bool LiveFigures::on_frame(std::int64_t now_usec) {
	if (const GubbinsSampler *sampler = figures_.probes_held().sampler(); sampler != nullptr && sampler->frame_number() != frame_seen_) {
		frame_seen_ = sampler->frame_number();
		for (std::size_t part = 0; part < PARTS; ++part) {
			// One drawn while a headset is not in use is no measure of the game.
			if (frames_[part].has_value() && sampler->last_measured()) {
				frames_[part]->push(static_cast<float>(logic::part_of(sampler->last(), static_cast<logic::SampledPart>(part))));
			}
		}
	}
	if (!figures_.tick(now_usec)) {
		return false;
	}
	figures_.read(values_);
	hide_undrawn();
	for (std::size_t slot = 0; slot < histories_.size(); ++slot) {
		if (histories_[slot].has_value()) {
			histories_[slot]->push(static_cast<float>(values_[slot]));
		}
	}
	return true;
}

LiveFigures::Samples LiveFigures::samples(std::uint32_t slot, std::int64_t last_usec) const {
	Samples told;
	const std::optional<std::size_t> part = part_of(slot);
	if (!part.has_value()) {
		const logic::FixedRing &history = *histories_[slot];
		const std::size_t count = std::min(history.count(), static_cast<std::size_t>(std::max<std::int64_t>(last_usec / FRAME_INTERVAL_USEC, 1)));
		for (std::size_t index = history.count() - count; index < history.count(); ++index) {
			told.values.push_back(history.at(index));
		}
		told.seconds = static_cast<double>(count) * static_cast<double>(FRAME_INTERVAL_USEC) / 1e6;
		return told;
	}
	told.is_every_frame = true;
	const logic::FixedRing &whole = *frames_[WHOLE_FRAME];
	const logic::FixedRing &frames = *frames_[*part];
	const double most_ms = static_cast<double>(last_usec) / 1e3;
	double covered_ms = 0.0;
	const bool is_rate = figures_.figure(slot).source == FigureSource::FRAMES_PER_SECOND;
	for (std::size_t index = whole.count(); index-- > 0 && covered_ms < most_ms;) {
		covered_ms += whole.at(index);
		const float value = frames.at(index);
		told.values.push_back(is_rate ? 1000.0f / value : value);
	}
	told.seconds = covered_ms / 1e3;
	return told;
}

} // namespace gubbins
