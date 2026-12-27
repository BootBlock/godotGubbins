#include "modules/gpu_passes/pass_figures.h"

#include <array>
#include <cstddef>
#include <limits>

#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/gpu_passes/pass_meter.h"

namespace gubbins::gpu_passes {

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

/// One of a pass's figures: the suffix that names it after the pass's path, how it is written, its text (with the
/// path for `{path}`), and what reads it.
struct Measure {
	std::string_view suffix;
	logic::ValueUnit unit;
	std::int32_t precision;
	/// Null for the mean, whose label is the path.
	const char *label;
	const char *tooltip;
	std::optional<double> (*read)(const PassWindow &window, PassId pass);
};

/// Every figure a pass has; the first, its mean, is the one with no suffix.
constexpr std::array<Measure, 6> MEASURES{ {
		{ "", logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION, nullptr,
				"The GPU time of the pass {path} in a frame: the mean of the last 1,200 frames.",
				[](const PassWindow &window, PassId pass) { return window.mean_ms(pass); } },
		{ ".median", logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION, "{path} median",
				"The GPU time of the pass {path} in a frame: the median of the last 1,200 frames.",
				[](const PassWindow &window, PassId pass) { return window.percentile_ms(pass, 0.50); } },
		{ ".p95", logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION, "{path} 95th percentile",
				"The GPU time that the pass {path} stays under in 95 % of the last 1,200 frames.",
				[](const PassWindow &window, PassId pass) { return window.percentile_ms(pass, 0.95); } },
		{ ".p99", logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION, "{path} 99th percentile",
				"The GPU time that the pass {path} stays under in 99 % of the last 1,200 frames.",
				[](const PassWindow &window, PassId pass) { return window.percentile_ms(pass, 0.99); } },
		{ ".worst", logic::ValueUnit::MILLISECONDS, PASS_MS_PRECISION, "{path} worst",
				"The longest GPU time of the pass {path} in the last 1,200 frames.",
				[](const PassWindow &window, PassId pass) { return window.worst_ms(pass); } },
		{ ".share", logic::ValueUnit::PERCENT, 1, "{path} share",
				"The part of the frame's GPU time that the pass {path} takes, over the last 1,200 frames. It needs the "
				"renderer's own marks.",
				[](const PassWindow &window, PassId pass) { return window.share_percent(pass); } },
} };

} // namespace

std::optional<Figure> PassFamily::resolve(std::string_view id, const GubbinsHost &host) const {
	const std::size_t prefix = root().size() + 1;
	if (!in_family(id, root()) || id.size() <= prefix) {
		return std::nullopt;
	}
	std::string_view path = id.substr(prefix);
	std::size_t index = 0;
	for (std::size_t suffixed = 1; suffixed < MEASURES.size(); ++suffixed) {
		const std::string_view suffix = MEASURES[suffixed].suffix;
		if (path.size() > suffix.size() && path.ends_with(suffix)) {
			path.remove_suffix(suffix.size());
			index = suffixed;
			break;
		}
	}
	const Measure &measure = MEASURES[index];
	const godot::String text = string_of(path);
	Figure figure;
	figure.source = FigureSource::FAMILY;
	figure.family = this;
	figure.name = godot::StringName(text);
	figure.monitor = static_cast<std::int32_t>(index);
	figure.interval_usec = FRAME_INTERVAL_USEC;
	figure.unit = measure.unit;
	figure.precision = measure.precision;
	figure.label = measure.label != nullptr ? host.translate_filled(measure.label, { { "path", text } }) : text;
	figure.tooltip = host.translate_filled(measure.tooltip, { { "path", text } });
	return figure;
}

void PassFamily::list_ids(godot::PackedStringArray &ids) const {
	const godot::String prefix = string_of(root()) + ".";
	const PassMeter &meter = PassMeter::shared();
	for (PassId pass = 0; pass < meter.paths().size(); ++pass) {
		if (meter.table().passes()[pass].renderer != renderer_) {
			continue;
		}
		for (const Measure &measure : MEASURES) {
			ids.push_back(prefix + godot::String(meter.paths()[pass]) + string_of(measure.suffix));
		}
	}
}

std::unique_ptr<FigureFeed> PassFamily::make_feed(const GubbinsHost & /*host*/) const {
	return std::make_unique<PassFeed>(*this, renderer_);
}

const PassFamily &pass_family() {
	static const PassFamily family(false);
	return family;
}

const PassFamily &renderer_pass_family() {
	static const PassFamily family(true);
	return family;
}

PassMeterFeed::~PassMeterFeed() {
	if (held_) {
		PassMeter::shared().release();
	}
}

void PassMeterFeed::set_held(bool held) {
	if (held == held_) {
		return;
	}
	held_ = held;
	if (held) {
		PassMeter::shared().hold();
	} else {
		PassMeter::shared().release();
	}
}

double PassMeterFeed::value(const Figure & /*figure*/) const {
	return NOT_MEASURED;
}

double PassMeterFeed::text_band_value(const Figure & /*figure*/) const {
	return NOT_MEASURED;
}

double PassFeed::value(const Figure &figure) const {
	if (!held()) {
		return NOT_MEASURED;
	}
	const PassMeter &meter = PassMeter::shared();
	const std::optional<PassId> pass = meter.find(figure.name, renderer_);
	if (!pass.has_value()) {
		return NOT_MEASURED;
	}
	return MEASURES[static_cast<std::size_t>(figure.monitor)].read(meter.window(), *pass).value_or(NOT_MEASURED);
}

} // namespace gubbins::gpu_passes
