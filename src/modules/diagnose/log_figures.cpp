#include "modules/diagnose/log_figures.h"

#include <array>
#include <cmath>
#include <cstddef>

#include <godot_cpp/variant/array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"
#include "core/text.h"
#include "modules/diagnose/log_meter.h"

namespace gubbins {

namespace {

/// The figures, as `Figure::monitor` numbers them.
enum LogFigure : std::int32_t { PER_FRAME, PER_SECOND };
constexpr std::array<std::string_view, 2> MEMBERS{ "per_frame", "per_second" };

constexpr std::int64_t SECOND_USEC = 1'000'000;
/// The most places that a finding names.
constexpr std::size_t MOST_NAMED = 8;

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

void LogFeed::set_held(bool held) {
	if (held == held_) {
		return;
	}
	held_ = held;
	if (held) {
		LogMeter::acquire();
	} else {
		LogMeter::release();
		restart();
	}
}

void LogFeed::sample(std::int64_t now_usec, const FigureContext &context, const GubbinsHost & /*host*/) {
	const diagnose::LogTally *tally = held_ ? LogMeter::tally() : nullptr;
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
	return figure.monitor == PER_FRAME ? per_frame_ : per_second_;
}

void LogFeed::add_places(godot::PackedStringArray &places, const GubbinsHost &host) const {
	const diagnose::LogTally *tally = held_ ? LogMeter::tally() : nullptr;
	if (tally == nullptr) {
		return;
	}
	const std::vector<diagnose::LogPlace> all = tally->places(diagnose::LogTally::MOST_PLACES + 1);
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

} // namespace gubbins
