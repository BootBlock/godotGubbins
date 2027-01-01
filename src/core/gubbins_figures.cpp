#include "core/gubbins_figures.h"

#include <optional>

#include <godot_cpp/core/class_db.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_text.h"
#include "core/gubbins_host.h"
#include "core/text.h"

namespace gubbins {

namespace {

const char *kind_name(FigureKind kind) {
	switch (kind) {
		case FigureKind::VALUE:
			return "value";
		case FigureKind::GRAPH:
			return "graph";
		case FigureKind::HEADING:
			return "heading";
		case FigureKind::TEXT:
			return "text";
		case FigureKind::TABLE:
			return "table";
		case FigureKind::SUMMARY:
			return "summary";
	}
	return "value";
}

} // namespace

void GubbinsFigures::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("get_ids"), &GubbinsFigures::get_ids);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("has", "id"), &GubbinsFigures::has);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("get_missing_module", "id"),
			&GubbinsFigures::get_missing_module);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("describe", "id"), &GubbinsFigures::describe);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("get_name_of", "expression"), &GubbinsFigures::get_name_of);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("write_value", "expression", "value"),
			&GubbinsFigures::write_value);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("register_source", "key", "source"),
			&GubbinsFigures::register_source);
	ClassDB::bind_static_method("GubbinsFigures", D_METHOD("unregister_source", "key"),
			&GubbinsFigures::unregister_source);
}

godot::PackedStringArray GubbinsFigures::get_ids() {
	return figure_ids();
}

bool GubbinsFigures::has(const godot::String &id) {
	return resolve_figure(utf8_of(id), *GubbinsHost::get_installed().ptr()).has_value();
}

godot::String GubbinsFigures::get_missing_module(const godot::String &id) {
	return string_of(figure_missing_module(utf8_of(id)));
}

godot::Dictionary GubbinsFigures::describe(const godot::String &id) {
	godot::Dictionary described;
	const std::optional<Figure> figure = resolve_figure(utf8_of(id), *GubbinsHost::get_installed().ptr());
	if (!figure.has_value()) {
		return described;
	}
	described["kind"] = kind_name(figure->kind);
	described["label"] = figure->label;
	described["tooltip"] = figure->tooltip;
	described["unit"] = static_cast<int64_t>(figure->unit);
	described["budget"] = figure->budget;
	return described;
}

godot::String GubbinsFigures::get_name_of(const godot::String &expression) {
	return figure_name(expression, *GubbinsHost::get_installed().ptr());
}

godot::String GubbinsFigures::write_value(const godot::String &expression, double value) {
	return figure_value(expression, value, *GubbinsHost::get_installed().ptr());
}

void GubbinsFigures::register_source(const godot::StringName &key, const godot::Ref<GubbinsSource> &source) {
	register_figure_source(key, source);
}

void GubbinsFigures::unregister_source(const godot::StringName &key) {
	unregister_figure_source(key);
}

} // namespace gubbins
