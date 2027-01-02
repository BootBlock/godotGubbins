#include "modules/diagnose/bound_by_feed.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_machine_memory.h"
#include "core/gubbins_sampler.h"
#include "core/logic/memory_reading.h"
#include "core/text.h"
#include "modules/diagnose/gubbins_diagnosis.h"

namespace gubbins {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
/// The bytes of the "GB" "Bound by" shows memory in: a binary gigabyte, as the operating system's own tools count.
constexpr double GIB = 1024.0 * 1024.0 * 1024.0;

/// The budget figure the frame is judged against.
const char *const FRAME_BUDGET = "frame_ms";

/// What the system says of the game's video memory (the module Counters).
constexpr std::string_view VIDEO_USED = "counter.video_memory_used";
constexpr std::string_view VIDEO_BUDGET = "counter.video_memory_budget";

/// The ids of the causes, in the order of `logic::BoundCause`.
constexpr std::array<std::string_view, 10> CAUSES{ "none", "capped", "gpu", "memory", "video_memory", "physics",
	"process", "draw", "waiting", "host" };
static_assert(CAUSES.size() == static_cast<std::size_t>(logic::BoundCause::HOST) + 1);
// The catalogue reserves the family's root for Diagnose, so a layout that names "Bound by" loads without it.
static_assert(std::any_of(MODULE_FIGURE_FAMILIES.begin(), MODULE_FIGURE_FAMILIES.end(),
		[](const ModuleFigureFamily &reserved) {
			return reserved.root == BoundByFamily::ROOT && reserved.module == GubbinsDiagnosis::MODULE;
		}));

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
					bytes_in(pressure, "available_bytes", GubbinsMachineMemory::physical_free_bytes());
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

std::optional<Figure> BoundByFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.interval_usec = FRAME_INTERVAL_USEC;
	if (id == ROOT) {
		figure.kind = FigureKind::TEXT;
		figure.budget = godot::StringName(FRAME_BUDGET);
		figure.label = host.translate("Bound by");
		figure.tooltip = host.translate(
				"What holds the frame rate back, judged every 2.5 seconds from the frame's parts: the frame cap or "
				"vertical sync, the GPU, memory, physics, the game's logic, the CPU's half of rendering, or a wait "
				"outside the game.");
		return figure;
	}
	if (!in_family(id, ROOT)) {
		return std::nullopt;
	}
	const std::string_view cause = id.substr(ROOT.size() + 1);
	for (std::size_t index = 0; index < CAUSES.size(); ++index) {
		if (CAUSES[index] == cause) {
			figure.monitor = static_cast<std::int32_t>(index);
			figure.label = host.translate("Bound by") + ": " + string_of(cause);
			figure.tooltip = host.translate("1 while the last \"Bound by\" verdict names this cause, else 0.");
			return figure;
		}
	}
	return std::nullopt;
}

void BoundByFamily::list_ids(godot::PackedStringArray &ids) const {
	const godot::String root = string_of(ROOT);
	ids.push_back(root);
	for (const std::string_view cause : CAUSES) {
		ids.push_back(root + godot::String(".") + string_of(cause));
	}
}

std::unique_ptr<FigureFeed> BoundByFamily::make_feed(const GubbinsHost &host) const {
	return std::make_unique<BoundByFeed>(*this, host);
}

const BoundByFamily &bound_by_family() {
	static const BoundByFamily family;
	return family;
}

BoundByFeed::BoundByFeed(const BoundByFamily &family, const GubbinsHost &host) : FigureFeed(family) {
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
		add_source_once(sources_, figure->source_object);
	}
	bound_.set_host_parts(parts);
	host_values_.assign(host_rows_.size(), NOT_MEASURED);
	const std::optional<Figure> used = resolve_figure(VIDEO_USED, host);
	const std::optional<Figure> budget = resolve_figure(VIDEO_BUDGET, host);
	if (used.has_value() && budget.has_value() && !host.memory_pressure().has("video_shortfall")) {
		video_used_ = *used;
		video_budget_ = *budget;
		video_feed_ = video_used_.family->make_feed(host);
		video_feed_->declare(video_used_);
		video_feed_->declare(video_budget_);
	}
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

void BoundByFeed::sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost &host) {
	if (context.sampler == nullptr) {
		return;
	}
	if (video_feed_ != nullptr) {
		video_feed_->sample(now_usec, context, host);
	}
	const logic::FrameTotals &totals = context.sampler->totals();
	logic::FrameParts means;
	const bool timed = marked_ && totals.means_since(mark_, means);
	mark_ = totals;
	marked_ = true;
	if (!timed) {
		return;
	}
	Figure gpu;
	gpu.source = FigureSource::RENDER_GPU;
	// NAN while the view's measurement has no reading: no GPU reading, as the judgement counts it.
	const double gpu_ms = read_figure(gpu, context);
	for (std::size_t index = 0; index < host_rows_.size(); ++index) {
		const godot::PackedFloat64Array &values = host_rows_[index].source->values();
		const std::int32_t row = host_rows_[index].row;
		host_values_[index] = row < values.size() ? values[row] : NOT_MEASURED;
	}
	bound_.add(now_usec, means.frame_ms, means.physics_ms, means.process_ms, means.draw_ms, gpu_ms, host_values_);
	if (!bound_.is_due(now_usec)) {
		GubbinsHost::keep_screen_known();
		return;
	}
	godot::Dictionary pressure = host.memory_pressure();
	add_video_memory(pressure);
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
}

void BoundByFeed::set_held(bool held) {
	if (video_feed_ != nullptr) {
		video_feed_->set_held(held);
	}
}

void BoundByFeed::add_video_memory(godot::Dictionary &pressure) const {
	if (video_feed_ == nullptr || pressure.has("video_shortfall")) {
		return;
	}
	const double used = video_feed_->value(video_used_);
	const double budget = video_feed_->value(video_budget_);
	if (const std::int64_t shortfall = logic::video_shortfall(used, budget); shortfall > 0) {
		pressure["video_shortfall"] = shortfall;
		pressure["video_used_bytes"] = static_cast<int64_t>(used);
		pressure["video_bytes"] = static_cast<int64_t>(budget);
	}
}

double BoundByFeed::value(const Figure &figure) const {
	if (figure.kind == FigureKind::TEXT || !judged_) {
		return NOT_MEASURED;
	}
	return static_cast<std::int32_t>(cause_) == figure.monitor ? 1.0 : 0.0;
}

const godot::String &BoundByFeed::text(const Figure & /*figure*/) const {
	return text_;
}

double BoundByFeed::text_band_value(const Figure & /*figure*/) const {
	return judged_ ? frame_ms_ : NOT_MEASURED;
}

} // namespace gubbins
