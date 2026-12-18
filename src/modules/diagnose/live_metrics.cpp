#include "modules/diagnose/live_metrics.h"

#include <algorithm>
#include <limits>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"

namespace gubbins {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

double part_of(const logic::FrameParts &means, GubbinsSampler::Part part) {
	switch (part) {
		case GubbinsSampler::PART_FRAME:
			return means.frame_ms;
		case GubbinsSampler::PART_PHYSICS:
			return means.physics_ms;
		case GubbinsSampler::PART_PROCESS:
			return means.process_ms;
		case GubbinsSampler::PART_DRAW:
			return means.draw_ms;
		default:
			return means.work_ms;
	}
}

/// The main window's viewport, whose render time the GPU figures read.
godot::RID main_viewport() {
	const godot::SceneTree *tree =
			godot::Object::cast_to<godot::SceneTree>(godot::Engine::get_singleton()->get_main_loop());
	return tree != nullptr && tree->get_root() != nullptr ? tree->get_root()->get_viewport_rid() : godot::RID();
}

void add_once(std::vector<godot::Ref<GubbinsSource>> &sources, const godot::Ref<GubbinsSource> &source) {
	if (source.is_valid() && std::find(sources.begin(), sources.end(), source) == sources.end()) {
		sources.push_back(source);
	}
}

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
			add_once(sources_, figure->source_object);
			break;
		default:
			break;
	}
	if (figure->needs_bound_by() && !bound_by_.has_value()) {
		bound_by_.emplace();
		bound_by_->build(*host_.ptr());
		for (const godot::Ref<GubbinsSource> &source : bound_by_->sources()) {
			add_once(sources_, source);
		}
	}
	slot.figure = std::move(*figure);
	slots_.push_back(std::move(slot));
	return static_cast<std::uint32_t>(slots_.size() - 1);
}

void LiveMetrics::clear_slots() {
	hold(false);
	slots_.clear();
	sources_.clear();
	bound_by_.reset();
}

void LiveMetrics::hold(bool held) {
	if (held == holding_) {
		return;
	}
	holding_ = held;
	if (probes_.is_null()) {
		probes_ = GubbinsProbes::get_shared();
	}
	if (held) {
		const bool needs_sampler = std::any_of(slots_.begin(), slots_.end(),
				[](const Slot &slot) { return slot.figure.needs_sampler(); });
		const bool needs_render_time = std::any_of(slots_.begin(), slots_.end(),
				[](const Slot &slot) { return slot.figure.needs_render_time(); });
		if (needs_sampler) {
			sampler_ = probes_->acquire_sampler();
		}
		viewport_ = needs_render_time ? main_viewport() : godot::RID();
		if (viewport_.is_valid()) {
			probes_->acquire_render_time(viewport_);
		}
		for (const godot::Ref<GubbinsSource> &source : sources_) {
			source->acquire_shown();
		}
		if (bound_by_.has_value()) {
			bound_by_->restart();
		}
		sample_clock_.reset();
		start_window();
		return;
	}
	for (const godot::Ref<GubbinsSource> &source : sources_) {
		source->release_shown();
	}
	if (viewport_.is_valid()) {
		probes_->release_render_time(viewport_);
		viewport_ = godot::RID();
	}
	if (sampler_.is_valid()) {
		sampler_.unref();
		probes_->release_sampler();
	}
}

FigureContext LiveMetrics::context() const {
	return FigureContext{ sampler_.ptr(), viewport_, bound_by_.has_value() ? &*bound_by_ : nullptr };
}

void LiveMetrics::start_window() {
	if (sampler_.is_valid()) {
		mark_ = sampler_->totals();
	}
	for (Slot &slot : slots_) {
		slot.sum = 0.0;
		slot.samples = 0;
	}
}

void LiveMetrics::tick(std::int64_t now_usec) {
	if (!holding_ || !sample_clock_.due(now_usec)) {
		return;
	}
	for (const godot::Ref<GubbinsSource> &source : sources_) {
		source->poll(now_usec);
	}
	const FigureContext reading = context();
	for (Slot &slot : slots_) {
		if (slot.reading != Reading::SAMPLED_MEAN) {
			continue;
		}
		const double value = read_figure(slot.figure, reading);
		// A view not measured yet reads 0: no sample, as "Bound by" counts it.
		const bool unmeasured = value != value ||
				((slot.figure.source == FigureSource::RENDER_GPU || slot.figure.source == FigureSource::RENDER_CPU) &&
						value <= 0.0);
		if (!unmeasured) {
			slot.sum += value;
			++slot.samples;
		}
	}
	if (bound_by_.has_value()) {
		bound_by_->sample(now_usec, reading, *host_.ptr());
	}
}

void LiveMetrics::read(std::span<double> values, std::int64_t /*now_usec*/) {
	const FigureContext reading = context();
	logic::FrameParts means;
	const bool timed = sampler_.is_valid() && sampler_->totals().means_since(mark_, means);
	for (std::size_t index = 0; index < slots_.size() && index < values.size(); ++index) {
		const Slot &slot = slots_[index];
		switch (slot.reading) {
			case Reading::FRAME_MEAN:
				values[index] = timed ? part_of(means, slot.figure.part) : NOT_MEASURED;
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
