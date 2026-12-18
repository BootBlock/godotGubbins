#include "modules/capture/scope_figures.h"

#include <limits>

#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/capture/scope_recorder.h"

namespace gubbins::capture {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

/// What `Figure::monitor` holds for a scope figure: its scope's id, and whether it reads calls.
constexpr std::int32_t member_of(ScopeId id, bool calls) {
	return static_cast<std::int32_t>(id) * 2 + (calls ? 1 : 0);
}

} // namespace

std::optional<Figure> ScopeFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	ScopeRecorder *recorder = ScopeRecorder::get();
	if (recorder == nullptr || !in_family(id, ROOT) || id.size() <= ROOT.size() + 1) {
		return std::nullopt;
	}
	std::string_view name = id.substr(ROOT.size() + 1);
	const bool calls = name.size() > CALLS.size() && name.ends_with(CALLS);
	if (calls) {
		name.remove_suffix(CALLS.size());
	}
	const godot::String text = string_of(name);
	const ScopeId scope = recorder->id_of(godot::StringName(text));
	if (scope == OVERFLOW_SCOPE) {
		return std::nullopt;
	}
	recorder->windows().watch(scope);

	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.monitor = member_of(scope, calls);
	figure.interval_usec = FRAME_INTERVAL_USEC;
	if (calls) {
		figure.unit = logic::ValueUnit::NONE;
		figure.precision = 1;
		figure.label = host.translate_filled("{name} calls", { { "name", text } });
		figure.tooltip = host.translate_filled(
				"The calls of the cost scope {name} a frame: the mean of the last 1,200 frames recorded.",
				{ { "name", text } });
	} else {
		figure.unit = logic::ValueUnit::MILLISECONDS;
		figure.precision = 2;
		figure.label = text;
		figure.tooltip = host.translate_filled(
				"The time a frame spent in the cost scope {name}, every thread together: the mean of the last 1,200 "
				"frames recorded.",
				{ { "name", text } });
	}
	return figure;
}

void ScopeFamily::list_ids(godot::PackedStringArray &ids) const {
	const ScopeRecorder *recorder = ScopeRecorder::get();
	if (recorder == nullptr) {
		return;
	}
	const godot::String prefix = string_of(ROOT) + ".";
	const godot::String suffix = string_of(CALLS);
	for (const godot::String &name : recorder->names()) {
		ids.push_back(prefix + name);
		ids.push_back(prefix + name + suffix);
	}
}

std::unique_ptr<FigureFeed> ScopeFamily::make_feed(const GubbinsHost & /*host*/) const {
	return std::make_unique<ScopeFeed>(*this);
}

const ScopeFamily &scope_family() {
	static const ScopeFamily family;
	return family;
}

ScopeFeed::~ScopeFeed() {
	set_held(false);
}

void ScopeFeed::set_held(bool held) {
	if (held == held_) {
		return;
	}
	ScopeRecorder *recorder = ScopeRecorder::get();
	if (recorder == nullptr) {
		held_ = false;
		return;
	}
	held_ = held;
	if (held) {
		recorder->acquire();
	} else {
		recorder->release();
	}
}

double ScopeFeed::value(const Figure &figure) const {
	ScopeRecorder *recorder = ScopeRecorder::get();
	if (recorder == nullptr || !held_) {
		return NOT_MEASURED;
	}
	const auto scope = static_cast<ScopeId>(figure.monitor / 2);
	return figure.monitor % 2 == 1 ? recorder->windows().mean_calls(scope) : recorder->windows().mean_ms(scope);
}

double ScopeFeed::text_band_value(const Figure & /*figure*/) const {
	return NOT_MEASURED;
}

} // namespace gubbins::capture
