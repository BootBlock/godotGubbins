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

/// The id of `text`, which may be in quotes, as an expression has an id with a space.
godot::String unquoted(const godot::String &text) {
	const bool is_quoted = text.length() > 2 && (text[0] == '\'' || text[0] == '"') && text[0] == text[text.length() - 1];
	return is_quoted ? text.substr(1, text.length() - 2) : text;
}

/// What `slope(<metric>, <window>)` is of.
struct Slope {
	godot::String metric;
	godot::String window;
};

/// `expression` read as a slope of one metric, or nothing where it is anything else.
std::optional<Slope> slope_of(const godot::String &expression) {
	if (!expression.begins_with(SLOPE_OPENING) || !expression.ends_with(")")) {
		return std::nullopt;
	}
	const godot::String inside = expression.trim_prefix(SLOPE_OPENING).trim_suffix(")").strip_edges();
	const bool is_quoted = inside.begins_with("'") || inside.begins_with("\"");
	const int64_t closing = is_quoted ? inside.find(inside.substr(0, 1), 1) : 0;
	const int64_t comma = closing < 0 ? -1 : inside.find(",", closing);
	if (comma < 0) {
		return std::nullopt;
	}
	const Slope slope{ unquoted(inside.substr(0, comma).strip_edges()), inside.substr(comma + 1).strip_edges() };
	const bool is_one_metric = is_quoted || !slope.metric.contains("(");
	return is_one_metric && !slope.metric.is_empty() && !slope.window.contains(",") && !slope.window.contains(")") ?
			std::optional<Slope>(slope) :
			std::nullopt;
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
		case EngineFact::PHYSICS_STEP:
		case EngineFact::MAX_PHYSICS_STEPS:
		case EngineFact::RENDER_PIXELS:
			break;
	}
	return {};
}

/// `value` in the unit of `figure`.
godot::String amount_text(const Figure &figure, double value) {
	const bool is_bytes = figure.unit == logic::ValueUnit::BYTES;
	return measured_text(value, figure.unit, is_bytes ? figure.precision : std::max(figure.precision, PRECISION));
}

} // namespace

godot::String metric_of_slope(const godot::String &expression) {
	const std::optional<Slope> slope = slope_of(expression);
	return slope.has_value() ? slope->metric : godot::String();
}

godot::String figure_name(const godot::String &expression, const GubbinsHost &host) {
	if (const std::optional<Slope> slope = slope_of(expression); slope.has_value()) {
		return value_figure(slope->metric, host).has_value() ?
				host.translate_filled("{figure}, change over {window}",
						{ { "figure", figure_name(slope->metric, host) }, { "window", window_text(slope->window) } }) :
				expression;
	}
	const godot::String id = unquoted(expression);
	const std::optional<Figure> figure = value_figure(id, host);
	if (!figure.has_value()) {
		return expression;
	}
	// These stand under a heading in the panel, and their labels say only which of its rows they are.
	if (id.begins_with("compiles_")) {
		if (const std::optional<Figure> heading = resolve_figure("heading.pipelines", host); heading.has_value()) {
			return host.translate_filled("{heading} ({figure})", { { "heading", heading->label }, { "figure", figure->label } });
		}
	}
	return figure->label;
}

godot::String figure_value(const godot::String &expression, double value, const GubbinsHost &host) {
	if (std::isnan(value)) {
		return host.translate("not measured");
	}
	const std::optional<Slope> slope = slope_of(expression);
	const std::optional<Figure> figure = value_figure(slope.has_value() ? slope->metric : unquoted(expression), host);
	if (slope.has_value()) {
		const godot::String amount =
				figure.has_value() ? amount_text(*figure, value) : godot::String::num(value, UNKNOWN_PRECISION);
		return host.translate_filled("{amount} a second", { { "amount", amount } });
	}
	if (!figure.has_value()) {
		return godot::String::num(value, UNKNOWN_PRECISION);
	}
	const godot::String word = setting_word(*figure, value, host);
	return word.is_empty() ? amount_text(*figure, value) : word;
}

} // namespace gubbins
