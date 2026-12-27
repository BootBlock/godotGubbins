#include "modules/diagnose/log_figures.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include <godot_cpp/variant/array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"
#include "core/text.h"
#include "modules/diagnose/hook_scan.h"
#include "modules/diagnose/log_meter.h"
#include "modules/diagnose/logic/idle_hook.h"

namespace gubbins {

namespace {

/// The figures, as `Figure::monitor` numbers them.
enum LogFigure : std::int32_t { PER_FRAME, PER_SECOND, IDLE_HOOKS };
constexpr std::array<std::string_view, 3> MEMBERS{ "per_frame", "per_second", "idle_hooks" };

constexpr std::int64_t SECOND_USEC = 1'000'000;
/// The most places that a finding names.
constexpr std::size_t MOST_NAMED = 8;

/// Adds the scripts that print the most.
void add_message_places(const diagnose::LogTally &tally, godot::PackedStringArray &places, const GubbinsHost &host) {
	const std::vector<diagnose::LogPlace> all = tally.places(diagnose::LogTally::MOST_PLACES + 1);
	double messages = 0.0;
	for (const diagnose::LogPlace &place : all) {
		messages += place.messages;
	}
	for (std::size_t index = 0; index < all.size() && index < MOST_NAMED; ++index) {
		const auto share = static_cast<std::int64_t>(std::llround(100.0 * all[index].messages / messages));
		const godot::String where =
				all[index].where.empty() ? host.translate("No script, or not known") : string_of(all[index].where);
		places.push_back(host.translate("%s: about %d%% of the messages") % godot::Array::make(where, share));
	}
}

/// Adds the functions that run for nothing on the most nodes.
void add_hook_places(const HookScan &scan, godot::PackedStringArray &places, const GubbinsHost &host) {
	const std::vector<HookScan::IdleHook> &hooks = scan.hooks();
	for (std::size_t index = 0; index < hooks.size() && index < MOST_NAMED; ++index) {
		const HookScan::IdleHook &hook = hooks[index];
		// The variable is at the value with which the function does not print.
		const godot::String text = hook.prints_when ? host.translate("%s: %s does nothing while %s is off (nodes: %d)") :
													  host.translate("%s: %s does nothing while %s is on (nodes: %d)");
		places.push_back(text %
				godot::Array::make(
						hook.where, string_of(diagnose::HOOKS[hook.function]), godot::String(hook.flag), hook.nodes));
	}
}

} // namespace

std::optional<Figure> LogFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	if (!in_family(id, ROOT) || id == ROOT) {
		return std::nullopt;
	}
	const std::string_view member = id.substr(ROOT.size() + 1);
	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.unit = logic::ValueUnit::COUNT;
	figure.interval_usec = COUNT_INTERVAL_USEC;
	if (member == MEMBERS[PER_FRAME]) {
		figure.monitor = PER_FRAME;
		figure.precision = 1;
		figure.label = host.translate("Log messages a frame");
		figure.tooltip = host.translate("The messages that the game prints in a frame, on average over the last second. "
										"Errors and warnings do not count.");
		return figure;
	}
	if (member == MEMBERS[PER_SECOND]) {
		figure.monitor = PER_SECOND;
		figure.precision = 0;
		figure.label = host.translate("Log messages a second");
		figure.tooltip = host.translate(
				"The messages that the game printed in the last second. Errors and warnings do not count.");
		return figure;
	}
	if (member == MEMBERS[IDLE_HOOKS]) {
		figure.monitor = IDLE_HOOKS;
		figure.precision = 0;
		figure.label = host.translate("Idle log functions");
		figure.tooltip = host.translate("The _process and _physics_process functions that only print, and that run while "
										"their switch is off. Each node counts.");
		return figure;
	}
	return std::nullopt;
}

void LogFamily::list_ids(godot::PackedStringArray &ids) const {
	for (const std::string_view member : MEMBERS) {
		ids.push_back(string_of(ROOT) + godot::String(".") + string_of(member));
	}
}

std::unique_ptr<FigureFeed> LogFamily::make_feed(const GubbinsHost & /*host*/) const {
	return std::make_unique<LogFeed>(*this);
}

const LogFamily &log_family() {
	static const LogFamily family;
	return family;
}

LogFeed::~LogFeed() {
	set_held(false);
}

void LogFeed::restart() {
	since_usec_ = -1;
	per_frame_ = NOT_MEASURED;
	per_second_ = NOT_MEASURED;
}

void LogFeed::declare(const Figure &figure) {
	(figure.monitor == IDLE_HOOKS ? reads_hooks_ : reads_messages_) = true;
}

void LogFeed::set_held(bool held) {
	if ((held && reads_messages_) != holds_messages_) {
		holds_messages_ = !holds_messages_;
		if (holds_messages_) {
			LogMeter::acquire();
		} else {
			LogMeter::release();
			restart();
		}
	}
	if ((held && reads_hooks_) != holds_hooks_) {
		holds_hooks_ = !holds_hooks_;
		if (holds_hooks_) {
			HookScan::acquire();
		} else {
			HookScan::release();
		}
	}
}

void LogFeed::sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost & /*host*/) {
	const diagnose::LogTally *tally = holds_messages_ ? LogMeter::tally() : nullptr;
	if (tally == nullptr || context.sampler == nullptr) {
		return;
	}
	if (since_usec_ >= 0 && now_usec - since_usec_ < SECOND_USEC) {
		return;
	}
	const std::int64_t messages = tally->messages();
	const logic::FrameTotals &frames = context.sampler->totals();
	if (since_usec_ >= 0) {
		const auto printed = static_cast<double>(messages - since_messages_);
		const std::int64_t drawn = frames.frames_since(since_frames_);
		per_second_ = printed * static_cast<double>(SECOND_USEC) / static_cast<double>(now_usec - since_usec_);
		per_frame_ = drawn > 0 ? printed / static_cast<double>(drawn) : NOT_MEASURED;
	}
	since_usec_ = now_usec;
	since_messages_ = messages;
	since_frames_ = frames;
}

double LogFeed::value(const Figure &figure) const {
	switch (figure.monitor) {
		case PER_FRAME:
			return per_frame_;
		case PER_SECOND:
			return per_second_;
		default:
			return holds_hooks_ ? HookScan::running()->count() : NOT_MEASURED;
	}
}

void LogFeed::add_places(
		std::span<const Figure *const> figures, godot::PackedStringArray &places, const GubbinsHost &host) const {
	const auto is_hook_figure = [](const Figure *figure) { return figure->monitor == IDLE_HOOKS; };
	if (holds_messages_ && !std::all_of(figures.begin(), figures.end(), is_hook_figure)) {
		add_message_places(*LogMeter::tally(), places, host);
	}
	if (holds_hooks_ && std::any_of(figures.begin(), figures.end(), is_hook_figure)) {
		add_hook_places(*HookScan::running(), places, host);
	}
}

} // namespace gubbins
