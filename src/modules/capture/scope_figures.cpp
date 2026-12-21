#include "modules/capture/scope_figures.h"

#include <array>
#include <cstddef>
#include <limits>

#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/capture/scope_recorder.h"

namespace gubbins::capture {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

/// One of a scope's figures: the suffix that names it after the scope's name, how it is written, its text (with the
/// scope's name for `{name}`), whether it reads the scope's notes, and what reads it from the windows.
struct Measure {
	std::string_view suffix;
	logic::ValueUnit unit;
	std::int32_t precision;
	/// Null for the scope's time, whose label is its name.
	const char *label;
	const char *tooltip;
	bool notes;
	double (ScopeWindows::*read)(ScopeId) const;
};

/// Every figure a scope has; the first, its time, is the one with no suffix.
constexpr std::array<Measure, 6> MEASURES{ {
		{ "", logic::ValueUnit::MILLISECONDS, 2, nullptr,
				"The time a frame spent in the cost scope {name}, every thread together: the mean of the last 1,200 "
				"frames recorded.",
				false, &ScopeWindows::mean_ms },
		{ ".calls", logic::ValueUnit::NONE, 1, "{name} calls",
				"The calls of the cost scope {name} a frame: the mean of the last 1,200 frames recorded.", false,
				&ScopeWindows::mean_calls },
		{ ".unseen", logic::ValueUnit::PERCENT, 1, "{name} unseen",
				"The share of the calls of the cost scope {name} made for an object out of sight, over the last 1,200 "
				"frames recorded: one freed, out of the tree, hidden or out of its view.",
				true, &ScopeWindows::unseen_percent },
		{ ".unchanged", logic::ValueUnit::PERCENT, 1, "{name} unchanged",
				"The share of the calls of the cost scope {name} that ended with the result they had the last time "
				"they ran, over the last 1,200 frames recorded.",
				true, &ScopeWindows::unchanged_percent },
		{ ".elements", logic::ValueUnit::NONE, 1, "{name} elements",
				"The elements a call of the cost scope {name} works on: the mean of the calls that gave them, over the "
				"last 1,200 frames recorded.",
				true, &ScopeWindows::mean_elements },
		{ ".scaling", logic::ValueUnit::NONE, 2, "{name} scaling",
				"How the time of the cost scope {name} grows with its elements, over its last 1,200 calls that gave "
				"them: 0 does not grow, 1 grows in line with them, 2 with their square.",
				true, &ScopeWindows::scaling },
} };

/// What `Figure::monitor` holds for a scope figure: its scope's id and its measure's index.
constexpr std::int32_t member_of(ScopeId id, std::size_t measure) {
	return static_cast<std::int32_t>(id) * static_cast<std::int32_t>(MEASURES.size()) +
			static_cast<std::int32_t>(measure);
}

} // namespace

std::optional<Figure> ScopeFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	ScopeRecorder *recorder = ScopeRecorder::get();
	if (recorder == nullptr || !in_family(id, ROOT) || id.size() <= ROOT.size() + 1) {
		return std::nullopt;
	}
	std::string_view name = id.substr(ROOT.size() + 1);
	std::size_t index = 0;
	for (std::size_t suffixed = 1; suffixed < MEASURES.size(); ++suffixed) {
		const std::string_view suffix = MEASURES[suffixed].suffix;
		if (name.size() > suffix.size() && name.ends_with(suffix)) {
			name.remove_suffix(suffix.size());
			index = suffixed;
			break;
		}
	}
	const Measure &measure = MEASURES[index];
	const godot::String text = string_of(name);
	const ScopeId scope = recorder->id_of(godot::StringName(text));
	if (scope == OVERFLOW_SCOPE) {
		return std::nullopt;
	}
	recorder->windows().watch(scope, measure.notes);

	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.monitor = member_of(scope, index);
	figure.interval_usec = FRAME_INTERVAL_USEC;
	figure.unit = measure.unit;
	figure.precision = measure.precision;
	figure.label = measure.label != nullptr ? host.translate_filled(measure.label, { { "name", text } }) : text;
	figure.tooltip = host.translate_filled(measure.tooltip, { { "name", text } });
	return figure;
}

void ScopeFamily::list_ids(godot::PackedStringArray &ids) const {
	const ScopeRecorder *recorder = ScopeRecorder::get();
	if (recorder == nullptr) {
		return;
	}
	const godot::String prefix = string_of(ROOT) + ".";
	for (const godot::String &name : recorder->names()) {
		for (const Measure &measure : MEASURES) {
			ids.push_back(prefix + name + string_of(measure.suffix));
		}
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
	const auto member = static_cast<std::size_t>(figure.monitor);
	const auto scope = static_cast<ScopeId>(member / MEASURES.size());
	return (recorder->windows().*MEASURES[member % MEASURES.size()].read)(scope);
}

double ScopeFeed::text_band_value(const Figure & /*figure*/) const {
	return NOT_MEASURED;
}

} // namespace gubbins::capture
