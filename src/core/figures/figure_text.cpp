#include "core/figures/figure_text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/text.h"

namespace gubbins {

namespace {

constexpr const char *SLOPE_OPENING = "slope(";
/// The fewest decimal places of a value that is not whole. Bytes have a scale that suits them, so they take their own.
constexpr std::int32_t PRECISION = 2;
/// The decimal places of a value that no figure names.
constexpr int64_t UNKNOWN_PRECISION = 3;

bool is_slope(const godot::String &expression) {
	return expression.begins_with(SLOPE_OPENING) && expression.find(")") == expression.length() - 1;
}

/// The value figure `id` names, or nothing.
std::optional<Figure> value_figure(const godot::String &id, const GubbinsHost &host) {
	std::optional<Figure> figure = resolve_figure(utf8_of(id), host);
	return figure.has_value() && figure->kind == FigureKind::VALUE ? figure : std::nullopt;
}

/// A window as a trigger writes it, "30s", its number and its unit apart.
godot::String window_text(const godot::String &window) {
	const std::string text = utf8_of(window);
	const std::size_t unit = text.find_first_not_of("0123456789.");
	return unit == std::string::npos || unit == 0 ? window : string_of(text.substr(0, unit) + " " + text.substr(unit));
}

/// The word for the reading `value` of a setting of the engine, or nothing where the setting is a quantity.
godot::String setting_word(const Figure &figure, double value, const GubbinsHost &host) {
	if (figure.source != FigureSource::ENGINE_FACT) {
		return {};
	}
	switch (static_cast<EngineFact>(figure.monitor)) {
		case EngineFact::PHYSICS_INTERPOLATION:
		case EngineFact::VSYNC:
		case EngineFact::SDFGI:
		case EngineFact::VOLUMETRIC_FOG:
		case EngineFact::SSIL:
			return host.translate(value != 0.0 ? "on" : "off");
		case EngineFact::GPU_INTEGRATED:
			return host.translate(value != 0.0 ? "yes" : "no");
		case EngineFact::MAX_FPS:
		case EngineFact::FRAME_CAP:
			return value == 0.0 ? host.translate("no cap") : godot::String();
		case EngineFact::PHYSICS_TICKS:
		case EngineFact::MAX_PHYSICS_STEPS:
		case EngineFact::RENDER_PIXELS:
			break;
	}
	return {};
}

} // namespace

godot::String metric_of_slope(const godot::String &expression) {
	return is_slope(expression) ? expression.trim_prefix(SLOPE_OPENING).get_slice(",", 0).strip_edges() :
								  godot::String();
}

godot::String figure_name(const godot::String &expression, const GubbinsHost &host) {
	if (const godot::String metric = metric_of_slope(expression); !metric.is_empty()) {
		const godot::String window = expression.get_slice(",", 1).trim_suffix(")").strip_edges();
		return value_figure(metric, host).has_value() && !window.is_empty() ?
				host.translate_filled("{figure}, change over {window}",
						{ { "figure", figure_name(metric, host) }, { "window", window_text(window) } }) :
				expression;
	}
	const std::optional<Figure> figure = value_figure(expression, host);
	if (!figure.has_value()) {
		return expression;
	}
	// These stand under a heading in the panel, and their labels say only which of its rows they are.
	if (expression.begins_with("compiles_")) {
		const std::optional<Figure> heading = resolve_figure("heading.pipelines", host);
		if (heading.has_value()) {
			return godot::String(", ").join({ heading->label, figure->label.to_lower() });
		}
	}
	return figure->label;
}

godot::String figure_value(const godot::String &expression, double value, const GubbinsHost &host) {
	if (std::isnan(value)) {
		return host.translate("not measured");
	}
	if (const godot::String metric = metric_of_slope(expression); !metric.is_empty()) {
		return host.translate_filled("{amount} a second", { { "amount", figure_value(metric, value, host) } });
	}
	const std::optional<Figure> figure = value_figure(expression, host);
	if (!figure.has_value()) {
		return godot::String::num(value, UNKNOWN_PRECISION);
	}
	if (const godot::String word = setting_word(*figure, value, host); !word.is_empty()) {
		return word;
	}
	const bool is_bytes = figure->unit == logic::ValueUnit::BYTES;
	return measured_text(value, figure->unit, is_bytes ? figure->precision : std::max(figure->precision, PRECISION));
}

} // namespace gubbins
