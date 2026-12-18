#include "core/figures/bound_by_feed.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/gubbins_machine_memory.h"
#include "core/gubbins_sampler.h"
#include "core/text.h"

namespace gubbins {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
/// The bytes of the "GB" "Bound by" shows memory in: a binary gigabyte, as the operating system's own tools count.
constexpr double GIB = 1024.0 * 1024.0 * 1024.0;

/// The budget figure the frame is judged against.
const char *const FRAME_BUDGET = "frame_ms";

static_assert(static_cast<int>(logic::FramePart::NONE) == GubbinsRowSpec::FRAME_PART_NONE);
static_assert(static_cast<int>(logic::FramePart::PHYSICS) == GubbinsRowSpec::FRAME_PART_PHYSICS);
static_assert(static_cast<int>(logic::FramePart::PROCESS) == GubbinsRowSpec::FRAME_PART_PROCESS);
static_assert(static_cast<int>(logic::FramePart::DRAW) == GubbinsRowSpec::FRAME_PART_DRAW);

/// The whole number `pressure` holds at `key`, or `fallback` where it holds none.
int64_t bytes_in(const godot::Dictionary &pressure, const char *key, int64_t fallback) {
	const godot::Variant value = pressure.get(key, godot::Variant());
	const godot::Variant::Type type = value.get_type();
	if (type == godot::Variant::INT || type == godot::Variant::FLOAT) {
		return static_cast<int64_t>(static_cast<double>(value));
	}
	return fallback;
}

/// `template`, translated by `host`, filled from `values`, as GDScript's `%` fills it.
godot::String filled(const GubbinsHost &host, const char *text, const godot::Array &values) {
	return host.translate(text) % values;
}

} // namespace

void read_memory_pressure(const godot::Dictionary &pressure, logic::BoundByLimits &limits) {
	limits.system_shortfall = bytes_in(pressure, "system_shortfall", 0);
	limits.video_shortfall = bytes_in(pressure, "video_shortfall", 0);
}

godot::String describe_bound_by(const logic::BoundBy &bound, logic::BoundCause cause, double cap_ms,
		const godot::String &cap_name, const godot::Dictionary &pressure, const godot::String &host_label,
		const GubbinsHost &host) {
	using godot::Array;
	// Each template is a literal through `translate`, so a catalogue's extraction finds it.
	switch (cause) {
		case logic::BoundCause::CAPPED:
			return filled(host, "Held by %s at %d FPS",
					Array::make(cap_name, static_cast<int64_t>(std::llround(1000.0 / cap_ms))));
		case logic::BoundCause::GPU:
			return filled(host, "GPU: %.1f of %.1f ms", Array::make(bound.gpu_ms(), bound.frame_ms()));
		case logic::BoundCause::MEMORY: {
			const int64_t available =
					bytes_in(pressure, "available_bytes", GubbinsMachineMemory::available_bytes());
			if (available >= 0) {
				return filled(host, "Memory: %.1f GB available",
						Array::make(static_cast<double>(available) / GIB));
			}
			return filled(host, "Memory: %.1f GB short",
					Array::make(static_cast<double>(bytes_in(pressure, "system_shortfall", 0)) / GIB));
		}
		case logic::BoundCause::VIDEO_MEMORY: {
			const int64_t used = bytes_in(pressure, "video_used_bytes", -1);
			const int64_t total = bytes_in(pressure, "video_bytes", 0);
			if (used >= 0 && total > 0) {
				return filled(host, "Video memory %d%% full",
						Array::make(static_cast<int64_t>(
								std::llround(100.0 * static_cast<double>(used) / static_cast<double>(total)))));
			}
			return filled(host, "Video memory: %.1f GB short",
					Array::make(static_cast<double>(bytes_in(pressure, "video_shortfall", 0)) / GIB));
		}
		case logic::BoundCause::PHYSICS:
			return filled(host, "Physics: %.1f of %.1f ms", Array::make(bound.physics_ms(), bound.frame_ms()));
		case logic::BoundCause::PROCESS:
			return filled(host, "Game logic: %.1f of %.1f ms", Array::make(bound.process_ms(), bound.frame_ms()));
		case logic::BoundCause::DRAW:
			return filled(host, "CPU rendering: %.1f of %.1f ms", Array::make(bound.draw_ms(), bound.frame_ms()));
		case logic::BoundCause::WAITING:
			return filled(host, "Waiting: work %.1f of %.1f ms",
					Array::make(bound.physics_ms() + bound.process_ms() + bound.draw_ms(), bound.frame_ms()));
		case logic::BoundCause::HOST:
			return filled(host, "%s: %.1f of %.1f ms",
					Array::make(host_label, bound.host_ms(bound.host_row()), bound.frame_ms()));
		case logic::BoundCause::NONE:
			break;
	}
	return host.translate("Measuring");
}

void BoundByFeed::build(const GubbinsHost &host) {
	host_rows_.clear();
	sources_.clear();
	std::vector<logic::FramePart> parts;
	// Once a build (a holder's build, or a source registered), so the ids' strings cost nothing a frame.
	const godot::PackedStringArray ids = figure_ids();
	for (const godot::String &id : ids) {
		const std::optional<Figure> figure = resolve_figure(utf8_of(id), host);
		if (!figure.has_value() || figure->source != FigureSource::SOURCE_ROW) {
			continue;
		}
		const godot::Ref<GubbinsRowSpec> spec = figure->source_object->get_rows()[figure->row];
		if (spec.is_null() || spec->get_frame_part() == GubbinsRowSpec::FRAME_PART_NONE) {
			continue;
		}
		host_rows_.push_back(HostRow{ figure->source_object, figure->row, figure->label });
		parts.push_back(static_cast<logic::FramePart>(spec->get_frame_part()));
		if (std::find(sources_.begin(), sources_.end(), figure->source_object) == sources_.end()) {
			sources_.push_back(figure->source_object);
		}
	}
	bound_.set_host_parts(parts);
	host_values_.assign(host_rows_.size(), NOT_MEASURED);
	measuring_ = host.translate("Measuring");
	restart();
}

void BoundByFeed::restart() {
	bound_.restart();
	marked_ = false;
	judged_ = false;
	cause_ = logic::BoundCause::NONE;
	frame_ms_ = 0.0;
	text_ = measuring_;
}

bool BoundByFeed::sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) {
	if (context.sampler == nullptr) {
		return false;
	}
	const logic::FrameTotals &totals = context.sampler->totals();
	logic::FrameParts means;
	const bool timed = marked_ && totals.means_since(mark_, means);
	mark_ = totals;
	marked_ = true;
	if (!timed) {
		return false;
	}
	Figure gpu;
	gpu.source = FigureSource::RENDER_GPU;
	const double gpu_ms = read_figure(gpu, context);
	for (std::size_t index = 0; index < host_rows_.size(); ++index) {
		const godot::PackedFloat64Array &values = host_rows_[index].source->values();
		const std::int32_t row = host_rows_[index].row;
		host_values_[index] = row < values.size() ? values[row] : NOT_MEASURED;
	}
	// A view not measured yet reads 0: no GPU reading, as the judgement counts it.
	bound_.add(now_usec, means.frame_ms, means.physics_ms, means.process_ms, means.draw_ms,
			gpu_ms > 0.0 ? gpu_ms : NOT_MEASURED, host_values_);
	if (!bound_.is_due(now_usec)) {
		return false;
	}
	const godot::Dictionary pressure = host.memory_pressure();
	logic::BoundByLimits limits;
	limits.target_frame_ms = host.budget(FRAME_BUDGET, host.tier_name());
	limits.cap_ms = host.frame_cap_ms();
	read_memory_pressure(pressure, limits);
	cause_ = bound_.judge(limits);
	const std::size_t row = bound_.host_row();
	text_ = describe_bound_by(bound_, cause_, limits.cap_ms,
			cause_ == logic::BoundCause::CAPPED ? host.frame_cap_name() : godot::String(), pressure,
			row < host_rows_.size() ? host_rows_[row].label : godot::String(), host);
	frame_ms_ = bound_.frame_ms();
	judged_ = true;
	bound_.restart();
	return true;
}

} // namespace gubbins
