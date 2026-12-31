#include "modules/redline/gubbins_board.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <span>
#include <utility>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/font_variation.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include "core/changed_signal.h"
#include "core/gubbins_modules.h"
#include "core/logic/bands.h"
#include "core/motion.h"
#include "core/text.h"

namespace gubbins {

namespace {

/// The widest value text a row writes, measured once a style to size the value column.
constexpr const char *WIDEST_VALUE = "8,888,888 fps";

// The board's spacing and sizes, in its units before its scale, where the theme does not set them.
/// The font sizes of a label, of a section's heading and of a graph's guide labels.
constexpr std::int32_t LABEL_SIZE = 13;
constexpr std::int32_t HEADING_SIZE = 12;
constexpr std::int32_t SCALE_SIZE = 11;
/// The space under a section's heading, and under a graph, to the next row's text.
constexpr float HEADING_BELOW = 8.0f;
constexpr float GRAPH_BELOW = 8.0f;
/// The gap between a figure and its unit.
constexpr float UNIT_GAP = 3.0f;
/// A legend swatch before a label, and the gap after it.
constexpr float SWATCH_WIDTH = 8.0f;
constexpr float SWATCH_HEIGHT = 2.0f;
constexpr float SWATCH_GAP = 4.0f;
/// A pin's mark after a label: its radius, and its gap from the label.
constexpr float PIN_RADIUS = 2.0f;
constexpr float PIN_GAP = 6.0f;
/// The room a graph keeps at its right end for its newest value's dot, which its guide labels end before.
constexpr float DOT_ROOM = 10.0f;
/// How far a board slides in from its edge as it opens.
constexpr float OPEN_SLIDE = 12.0f;
/// The share of the `bad` colour's alpha the band behind a marked sample takes, so the line stays the thing to read.
constexpr float MARKER_ALPHA = 0.35f;
/// The OpenType tag of tabular figures (`tnum`).
constexpr std::int64_t TABULAR_FIGURES = 1953396077;

/// The largest stacked sum of `frame`'s series over the samples they hold.
float stacked_peak(const draw::GraphFrame &frame) {
	if (frame.series_count == 0) {
		return 0.0f;
	}
	std::size_t held = frame.series[0]->count();
	for (std::size_t series = 1; series < frame.series_count; ++series) {
		held = std::min(held, frame.series[series]->count());
	}
	float peak = 0.0f;
	for (std::size_t index = 0; index < held; ++index) {
		float sum = 0.0f;
		for (std::size_t series = 0; series < frame.series_count; ++series) {
			const logic::FixedRing &ring = *frame.series[series];
			const float value = ring.at(ring.count() - held + index);
			sum += std::isnan(value) ? 0.0f : value;
		}
		peak = std::max(peak, sum);
	}
	return peak;
}

} // namespace

void GubbinsBoard::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("is_active"), &GubbinsBoard::is_active);
	ClassDB::bind_method(D_METHOD("work_at", "now_usec", "frame_usec"), &GubbinsBoard::work_at);
	ClassDB::bind_method(D_METHOD("get_self_time_mean_usec"), &GubbinsBoard::get_self_time_mean_usec);
	ClassDB::bind_method(D_METHOD("get_self_time_worst_usec"), &GubbinsBoard::get_self_time_worst_usec);
	ClassDB::bind_method(D_METHOD("get_last_self_time_usec"), &GubbinsBoard::get_last_self_time_usec);
	ClassDB::bind_method(D_METHOD("get_text_writes"), &GubbinsBoard::get_text_writes);
	ClassDB::bind_method(D_METHOD("get_row_count"), &GubbinsBoard::get_row_count);
	ClassDB::bind_method(D_METHOD("get_draw_item_count"), &GubbinsBoard::get_draw_item_count);
	ClassDB::bind_method(D_METHOD("get_graph_scrolls"), &GubbinsBoard::get_graph_scrolls);
	ClassDB::bind_method(D_METHOD("is_moving"), &GubbinsBoard::is_moving);
	ClassDB::bind_method(D_METHOD("get_value_colour", "row"), &GubbinsBoard::get_value_colour);
	ClassDB::bind_method(D_METHOD("set_ui_scale", "scale"), &GubbinsBoard::set_ui_scale);
	ClassDB::bind_method(D_METHOD("get_ui_scale"), &GubbinsBoard::get_ui_scale);
	ClassDB::bind_method(D_METHOD("set_probes", "probes"), &GubbinsBoard::set_probes);
	ClassDB::bind_method(D_METHOD("get_probes"), &GubbinsBoard::get_probes);
	ClassDB::bind_method(D_METHOD("set_pins", "pins"), &GubbinsBoard::set_pins);
	ClassDB::bind_method(D_METHOD("get_pins"), &GubbinsBoard::get_pins);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ui_scale", godot::PROPERTY_HINT_RANGE, "0.5,4,0.05"), "set_ui_scale",
			"get_ui_scale");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "probes", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsProbes",
						 godot::PROPERTY_USAGE_NONE),
			"set_probes", "get_probes");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "pins", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsPins"), "set_pins",
			"get_pins");
}

GubbinsBoard::GubbinsBoard() {
	module_on_ = GubbinsModules::is_active(MODULE);
	content_.create(get_canvas_item());
	background_.create(content_.rid());
	// The engine orders an item's children by draw index with an unstable sort, so siblings sharing the default index
	// (the background and a board's cells, more than 16 of them in an overlay) can swap and lay the background over the
	// text. A lower index keeps it under every sibling.
	godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(background_.rid(), -1);
	own_text_.create(content_.rid());
}

// Its `FigureHold` lets go of whatever it still holds.
GubbinsBoard::~GubbinsBoard() {
	hold_hitches(false);
}

void GubbinsBoard::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY:
			// The engine turns processing on at ready for a class that has `_process`; a board decides it itself.
			set_process(active_);
			break;
		case NOTIFICATION_ENTER_TREE:
		case NOTIFICATION_VISIBILITY_CHANGED:
			update_activity();
			break;
		case NOTIFICATION_EXIT_TREE:
			update_activity(true);
			break;
		case NOTIFICATION_THEME_CHANGED:
			// A theme that the game sets gives way to the suite's again. The board reads only the suite's theme, whose
			// changes the host tells, so a change of the game's theme builds nothing.
			if (!active_) {
				restyle_ = true;
				dirty_ = true;
			} else if (!theming_self_) {
				theming_self_ = true;
				theme_.apply(*this, *GubbinsHost::get_installed().ptr());
				theming_self_ = false;
			}
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			rebuild();
			break;
		case NOTIFICATION_RESIZED:
			if (active_ && built_ && !resizing_self_) {
				lay_out();
			}
			break;
		default:
			break;
	}
}

void GubbinsBoard::update_activity(bool leaving) {
	const bool should = module_on_ && !leaving && is_inside_tree() && is_visible_in_tree();
	if (should == active_) {
		return;
	}
	if (should) {
		// Still inactive here, so the items it sets and the theme it takes only mark the board for the build below.
		on_activating();
		theme_.apply(*this, *GubbinsHost::get_installed().ptr());
	}
	active_ = should;
	if (active_) {
		if (dirty_ || !built_ || catalogue_revision_ != figure_catalogue_revision() ||
				host_ != GubbinsHost::get_installed()) {
			build();
		}
		// Restarts each feed, so a span the board was hidden for never counts towards a verdict.
		hold_figures();
		for (RateGroup &group : groups_) {
			group.clock.reset();
		}
		for (const std::uint32_t index : graph_rows_) {
			rows_[index].graph.restart();
		}
		set_process(true);
	} else {
		set_process(false);
		hold_.release();
		// Nothing of a hidden board moves: every change lands at its end now.
		settle_motion();
	}
	hold_hitches(active_);
	listen_to_changed(host_, callable_mp(this, &GubbinsBoard::on_host_changed), active_);
	listen_to_changed(get_pins(), callable_mp(this, &GubbinsBoard::relay_pins_changed), active_);
	on_active_changed(active_);
	if (active_) {
		play_open();
	} else {
		retriggered(last_toggle_usec_);
	}
}

void GubbinsBoard::hold_hitches(bool held) {
	if (held && hitches_ == nullptr) {
		HitchMarks *marks = hitch_marks();
		hitches_ = marks != nullptr && marks->hold() ? marks : nullptr;
	} else if (!held && hitches_ != nullptr) {
		hitches_->release();
		hitches_ = nullptr;
	}
}

void GubbinsBoard::set_items(const godot::PackedStringArray &ids) {
	items_ = ids;
	rebuild();
}

void GubbinsBoard::rebuild() {
	if (!active_) {
		dirty_ = true;
		return;
	}
	build();
	hold_figures();
}

void GubbinsBoard::on_host_changed() {
	// A new palette or motion setting may come with it, and the theme is painted from the palette.
	restyle_ = true;
	theming_self_ = true;
	theme_.apply(*this, *GubbinsHost::get_installed().ptr());
	theming_self_ = false;
	rebuild();
}

void GubbinsBoard::relay_pins_changed() {
	if (marks_pins()) {
		draw_row_marks();
	}
	on_pins_changed();
}

void GubbinsBoard::set_pins(const godot::Ref<GubbinsPins> &pins) {
	// No pins means the shared set, so a board always has pins to listen to.
	const godot::Ref<GubbinsPins> next = pins.is_valid() ? pins : GubbinsPins::get_shared();
	if (rebind_changed(pins_, next, callable_mp(this, &GubbinsBoard::relay_pins_changed), active_) && active_) {
		relay_pins_changed();
	}
}

godot::Ref<GubbinsPins> GubbinsBoard::get_pins() const {
	if (pins_.is_null()) {
		pins_ = GubbinsPins::get_shared();
	}
	return pins_;
}

void GubbinsBoard::draw_background(const godot::Vector2 &size, bool shown) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(background_.rid());
	if (!shown) {
		return;
	}
	if (frame_.is_valid()) {
		frame_->draw(background_.rid(), godot::Rect2(godot::Vector2(), size));
	} else {
		server->canvas_item_add_rect(background_.rid(), godot::Rect2(godot::Vector2(), size), colour(ROLE_BACKGROUND));
	}
}

void GubbinsBoard::read_host() {
	// A board builds only while it works, so it listens to the host it reads.
	rebind_changed(host_, GubbinsHost::get_installed(), callable_mp(this, &GubbinsBoard::on_host_changed), active_);
	colours_ = host_->role_colours();
	draw::GraphLook look;
	look.series = { colours_[ROLE_GRAPH_LINE], colours_[ROLE_GRAPH_LINE_2], colours_[ROLE_GRAPH_LINE_3] };
	look.fill = colours_[ROLE_GRAPH_FILL];
	look.budget = colours_[ROLE_BUDGET_LINE];
	look.grid = colours_[ROLE_GRAPH_GRID];
	look.marker = colours_[ROLE_BAD];
	look.marker.a *= MARKER_ALPHA;
	look.scale = ui_scale_;
	graphs_.set_look(look);
	warning_share_ = host_->warning_share();
}

std::int32_t GubbinsBoard::scaled_size(std::int32_t size) const {
	return std::max(1, static_cast<std::int32_t>(std::lround(static_cast<float>(size) * ui_scale_)));
}

godot::Ref<godot::Theme> GubbinsBoard::suite_theme() const {
	return host_.is_valid() ? host_->suite_theme() : godot::Ref<godot::Theme>();
}

godot::StringName GubbinsBoard::type_with(godot::Theme::DataType data, const godot::StringName &name) const {
	const godot::Ref<godot::Theme> theme = suite_theme();
	if (theme.is_valid()) {
		// Not through the control, which would also ask the overrides on it and the themes of the game around it.
		for (const godot::StringName &type : { godot::StringName(get_class()), godot::StringName("GubbinsBoard") }) {
			if (theme->get_theme_item_list(data, type).has(name)) {
				return type;
			}
		}
	}
	return {};
}

godot::Ref<godot::Font> GubbinsBoard::font_or(const godot::StringName &name,
		const godot::Ref<godot::Font> &fallback) const {
	const godot::StringName type = type_with(godot::Theme::DATA_TYPE_FONT, name);
	return type.is_empty() ? fallback : suite_theme()->get_font(name, type);
}

float GubbinsBoard::constant_or(const godot::StringName &name, float fallback) const {
	const godot::StringName type = type_with(godot::Theme::DATA_TYPE_CONSTANT, name);
	return scaled(type.is_empty() ? fallback : static_cast<float>(suite_theme()->get_constant(name, type)));
}

std::int32_t GubbinsBoard::font_size_or(const godot::StringName &name, std::int32_t fallback) const {
	const godot::StringName type = type_with(godot::Theme::DATA_TYPE_FONT_SIZE, name);
	return type.is_empty() ? fallback : suite_theme()->get_font_size(name, type);
}

godot::Ref<godot::StyleBox> GubbinsBoard::box_or_none(const godot::StringName &name, const godot::StringName &type) const {
	const godot::Ref<godot::Theme> theme = suite_theme();
	return theme.is_valid() && theme->has_stylebox(name, type) ? theme->get_stylebox(name, type) : godot::Ref<godot::StyleBox>();
}

godot::Ref<godot::Font> GubbinsBoard::tabular(const godot::Ref<godot::Font> &font) {
	if (font.is_null()) {
		return font;
	}
	if (font == tabular_base_) {
		return tabular_font_;
	}
	// A copy of a variation keeps its weight and the rest; any other font is the base of a new one.
	const godot::Ref<godot::FontVariation> own = font;
	godot::Ref<godot::FontVariation> variation;
	if (own.is_valid()) {
		variation = own->duplicate();
	} else {
		variation.instantiate();
		variation->set_base_font(font);
	}
	godot::Dictionary features = variation->get_opentype_features().duplicate();
	features[TABULAR_FIGURES] = 1;
	variation->set_opentype_features(features);
	tabular_base_ = font;
	tabular_font_ = variation;
	return tabular_font_;
}

void GubbinsBoard::read_theme() {
	const godot::Ref<godot::Font> font = font_or("font", godot::ThemeDB::get_singleton()->get_fallback_font());
	const std::int32_t size = scaled_size(font_size_or("font_size", LABEL_SIZE));
	label_style_.set(font, size);
	heading_style_.set(font_or("heading_font", font), scaled_size(font_size_or("heading_font_size", HEADING_SIZE)));
	// Figures in a font with tabular figures, so a column of changing values holds still; their units in the labels'.
	const godot::Ref<godot::Font> own_figures = font_or("figure_font", godot::Ref<godot::Font>());
	const godot::Ref<godot::Font> figures = own_figures.is_valid() ? own_figures : tabular(font);
	figure_style_.set_figures(figures, size, font, scaled(UNIT_GAP));
	// A graph's scale is quiet: the labels' font at the small size, with tabular figures so its labels line up.
	scale_style_.set_figures(tabular(font), scaled_size(font_size_or("small_font_size", SCALE_SIZE)), font,
			scaled(UNIT_GAP));
	const Rhythm rhythm = default_rhythm();
	// Never shorter than a line, whatever the theme says, so no row's text runs into the next.
	row_pitch_ = std::max(constant_or("row_pitch", rhythm.row_pitch), label_style_.line_height());
	graph_height_ = constant_or("graph_height", rhythm.graph_height);
	section_gap_ = constant_or("section_gap", rhythm.section_gap);
	frame_ = box_or_none("panel", get_class());
	padding_ = frame_.is_valid() ? frame_->get_content_margin(godot::SIDE_LEFT) : default_padding();
	// Measured the way the values are drawn, so the column fits them exactly.
	value_width_ = figure_style_.value_width(WIDEST_VALUE);
	read_own_theme();
	restyle_ = false;
}

float GubbinsBoard::text_inset(const draw::TextStyle &style) const {
	return std::floor(std::max(0.0f, row_pitch_ - style.line_height()) * 0.5f);
}

float GubbinsBoard::space_above(const Row &row, bool first) const {
	return row.kind() == FigureKind::HEADING && !first ? section_gap_ : 0.0f;
}

float GubbinsBoard::row_height(const Row &row) const {
	// What follows a heading or a graph is a row whose text sits its inset into it: the space under them counts it.
	const float next_inset = text_inset(label_style_);
	switch (row.kind()) {
		case FigureKind::HEADING:
			return heading_style_.line_height() + std::max(0.0f, scaled(HEADING_BELOW) - next_inset);
		case FigureKind::GRAPH:
			return row_pitch_ + graph_height_ + std::max(0.0f, scaled(GRAPH_BELOW) - next_inset);
		case FigureKind::TABLE:
			return row_pitch_ * static_cast<float>(row.figure->table_lines);
		default:
			return row_pitch_;
	}
}

godot::Rect2 GubbinsBoard::graph_rect(const Row &row) const {
	return godot::Rect2(row.rect.position.x, row.rect.position.y + row_pitch_, row.rect.size.x, graph_height_);
}

void GubbinsBoard::build() {
	// A graph's tween steps its row by index: none may outlive the rows it steps.
	for (Row &row : rows_) {
		motion::stop(row.top_motion);
	}
	rows_.clear();
	groups_.clear();
	hold_.begin();
	widest_text_ = 0.0f;
	read_host();
	if (restyle_) {
		read_theme();
	}
	const godot::StringName tier = host_->tier_name();
	const godot::RID parent = rows_parent();
	if (!rows_text_.exists()) {
		rows_text_.create(parent);
		row_marks_.create(parent);
		godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(row_marks_.rid(), DRAW_MARKERS);
	}
	std::size_t graphs = 0;
	rows_.reserve(static_cast<std::size_t>(items_.size()));
	for (int64_t index = 0; index < items_.size(); ++index) {
		Row row;
		row.id = items_[index];
		const std::string id = utf8_of(row.id);
		row.figure = resolve_figure(id, *host_.ptr());
		if (!row.figure.has_value() && !figure_missing_module(id).empty()) {
			// A figure of a module that does not run: left out, as the module is.
			continue;
		}
		row.budget = std::numeric_limits<double>::quiet_NaN();
		row.label.create(rows_text_);
		godot::Color label_colour = colours_[ROLE_TEXT_MUTED];
		godot::String label_text;
		if (!row.figure.has_value()) {
			label_text = row.id + " ?";
			label_colour = colours_[ROLE_BAD];
		} else {
			label_text = row.figure->label;
			if (row.figure->kind != FigureKind::HEADING) {
				if (!row.figure->budget.is_empty()) {
					row.budget = host_->budget(row.figure->budget, tier);
				}
				row.feed = hold_.need(*row.figure, *host_.ptr());
			}
			if (row.figure->kind == FigureKind::GRAPH) {
				++graphs;
				row.scale.set_floor(std::isfinite(row.budget) && row.budget > 0.0 ? static_cast<float>(row.budget) :
																					  1.0f);
				// Its scale is drawn by its guides' labels, so its own row shows no value.
				for (draw::TextCell &guide : row.guide_labels) {
					guide.create(rows_text_);
				}
			} else if (row.figure->kind == FigureKind::TABLE) {
				row.table.create(rows_text_, static_cast<std::size_t>(row.figure->table_lines),
						static_cast<std::size_t>(row.figure->table_columns));
				widest_text_ = std::max(widest_text_,
						scaled(TableCells::NAME_WIDTH) +
								TableCells::column_width(figure_style_) * static_cast<float>(row.figure->table_columns));
				// Its headings are its label.
				label_text = godot::String();
			} else if (row.figure->kind != FigureKind::HEADING) {
				row.value.create(rows_text_);
			}
		}
		// A heading is quiet, smaller and heavier than a label, never coloured: the figures carry the colour.
		const bool heading = row.figure.has_value() && row.figure->kind == FigureKind::HEADING;
		if (!label_text.is_empty() &&
				row.label.show_text(label_text, label_colour, heading ? heading_style_ : label_style_)) {
			++text_writes_;
		}
		rows_.push_back(std::move(row));
	}
	// A layer of samples a graph, the array made again only when the count changed.
	graphs_.set_layers(graphs);
	std::uint32_t layer = 0;
	graph_rows_.clear();
	for (std::size_t index = 0; index < rows_.size(); ++index) {
		if (rows_[index].kind() == FigureKind::GRAPH) {
			rows_[index].graph.create(parent, DRAW_GRAPHS, graphs_, layer++);
			graph_rows_.push_back(static_cast<std::uint32_t>(index));
		}
	}
	for (std::size_t index = 0; index < rows_.size(); ++index) {
		const Row &row = rows_[index];
		if (!row.figure.has_value() || row.figure->kind == FigureKind::HEADING) {
			continue;
		}
		const std::int64_t interval = row.figure->interval_usec;
		auto group = std::find_if(groups_.begin(), groups_.end(),
				[interval](const RateGroup &held) { return held.clock.interval() == interval; });
		if (group == groups_.end()) {
			RateGroup added;
			added.clock = logic::RateClock(interval);
			groups_.push_back(std::move(added));
			group = groups_.end() - 1;
		}
		group->rows.push_back(static_cast<std::uint32_t>(index));
		add_source_once(group->sources, row.figure->source_object);
		const bool new_feed = row.feed != nullptr &&
				std::find(group->feeds.begin(), group->feeds.end(), row.feed) == group->feeds.end();
		if (new_feed) {
			// The sources a feed reads are polled with the rows that show it, just before it samples.
			group->feeds.push_back(row.feed);
			for (const godot::Ref<GubbinsSource> &source : row.feed->sources()) {
				add_source_once(group->sources, source);
			}
		}
	}
	assign_swatches();
	catalogue_revision_ = figure_catalogue_revision();
	built_ = true;
	dirty_ = false;
	on_built();
	lay_out();
}

void GubbinsBoard::assign_swatches() {
	// A section runs from one heading to the next; a graph of several series there is the legend's graph for the parts
	// its rows show.
	std::size_t section = 0;
	while (section < rows_.size()) {
		std::size_t end = section + 1;
		while (end < rows_.size() && rows_[end].kind() != FigureKind::HEADING) {
			++end;
		}
		std::uint32_t series = 0;
		for (std::size_t index = section; index < end && series == 0; ++index) {
			const Row &row = rows_[index];
			if (row.kind() == FigureKind::GRAPH && std::popcount(row.figure->series) > 1) {
				series = row.figure->series;
			}
		}
		for (std::size_t index = section; index < end && series != 0; ++index) {
			Row &row = rows_[index];
			if (row.kind() != FigureKind::VALUE || !row.figure.has_value() ||
					row.figure->source != FigureSource::SAMPLER) {
				continue;
			}
			const std::uint32_t bit = 1u << static_cast<std::uint32_t>(row.figure->part);
			if ((series & bit) != 0) {
				// The graph draws its series in the order of their parts, so the series' index is the count of the bits
				// below its own.
				row.swatch = std::popcount(series & (bit - 1u));
			}
		}
		section = end;
	}
}

void GubbinsBoard::lay_out() {
	place_rows();
	draw_row_marks();
	flush_text();
}

void GubbinsBoard::draw_row_marks() {
	if (!row_marks_.exists()) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(row_marks_.rid());
	const godot::Ref<GubbinsPins> pins = marks_pins() ? get_pins() : godot::Ref<GubbinsPins>();
	const float middle = std::floor(row_pitch_ * 0.5f);
	for (const Row &row : rows_) {
		if (!row.in_view) {
			continue;
		}
		const godot::Vector2 &at = row.rect.position;
		if (row.swatch >= 0) {
			const float height = scaled(SWATCH_HEIGHT);
			server->canvas_item_add_rect(row_marks_.rid(),
					godot::Rect2(at.x, at.y + middle - std::floor(height * 0.5f), scaled(SWATCH_WIDTH), height),
					colours_[static_cast<std::size_t>(ROLE_GRAPH_LINE + row.swatch)]);
		}
		if (pins.is_valid() && row.figure.has_value() && row.kind() != FigureKind::HEADING && pins->has(row.id)) {
			// A quiet dot after the label: the row shows on the overlay too, as its tooltip says.
			const float swatch = row.swatch >= 0 ? scaled(SWATCH_WIDTH + SWATCH_GAP) : 0.0f;
			const float radius = scaled(PIN_RADIUS);
			server->canvas_item_add_circle(row_marks_.rid(),
					godot::Vector2(at.x + swatch + row.label.width() + scaled(PIN_GAP) + radius, at.y + middle), radius,
					colours_[ROLE_TEXT_MUTED], true);
		}
	}
}

void GubbinsBoard::flush_text() {
	rows_text_.flush();
	own_text_.flush();
}

int64_t GubbinsBoard::get_draw_item_count() const {
	// The content and the background, and the rows' marks once the rows are built.
	auto count = static_cast<int64_t>(2 + (row_marks_.exists() ? 1 : 0) + rows_text_.item_count() +
			own_text_.item_count());
	for (const Row &row : rows_) {
		count += (row.label.owns_item() ? 1 : 0) + (row.value.owns_item() ? 1 : 0) + (row.graph.exists() ? 1 : 0) +
				row.table.own_items();
		for (const draw::TextCell &guide : row.guide_labels) {
			count += guide.owns_item() ? 1 : 0;
		}
	}
	return count + own_draw_item_count();
}

godot::PackedInt32Array GubbinsBoard::get_graph_scrolls() const {
	godot::PackedInt32Array scrolls;
	for (const std::uint32_t index : graph_rows_) {
		const Row &row = rows_[index];
		if (row.in_view) {
			scrolls.push_back(row.graph.lag());
			scrolls.push_back(row.graph.scroll());
		}
	}
	return scrolls;
}

bool GubbinsBoard::running(const godot::Ref<godot::Tween> &held) {
	return held.is_valid() && held->is_running();
}

bool GubbinsBoard::is_moving() const {
	if (running(open_fade_) || running(open_slide_) || own_motion_running()) {
		return true;
	}
	return std::any_of(rows_.begin(), rows_.end(), [](const Row &row) { return running(row.top_motion); });
}

godot::Color GubbinsBoard::get_value_colour(int64_t row) const {
	if (row < 0 || row >= static_cast<int64_t>(rows_.size()) || !rows_[static_cast<std::size_t>(row)].value.created()) {
		return godot::Color(0.0f, 0.0f, 0.0f, 0.0f);
	}
	return rows_[static_cast<std::size_t>(row)].value.colour();
}

bool GubbinsBoard::retriggered(std::int64_t &last_usec) {
	const auto now = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	const bool quick = last_usec > 0 && now - last_usec < RETRIGGER_USEC;
	last_usec = now;
	return quick;
}

void GubbinsBoard::play_open() {
	if (retriggered(last_toggle_usec_)) {
		return;
	}
	// A window of its own on the desktop (neither the game's nor embedded in it) is opened by the system, which
	// animates it as it does every window.
	const godot::Window *window = get_window();
	const godot::SceneTree *tree = get_tree();
	if (window != nullptr && tree != nullptr && window != tree->get_root() && !window->is_embedded()) {
		return;
	}
	const godot::Ref<godot::Tween> fade = motion::start(*this, open_fade_, motion::Kind::OPEN, motion::Channel::FADE);
	if (fade.is_valid()) {
		step_open_fade(0.0);
		fade->tween_method(callable_mp(this, &GubbinsBoard::step_open_fade), 0.0, 1.0,
				motion::seconds(motion::Kind::OPEN, motion::Channel::FADE));
	}
	const godot::Ref<godot::Tween> slide = motion::start(*this, open_slide_, motion::Kind::OPEN, motion::Channel::MOVE);
	if (slide.is_valid()) {
		const double from = scaled(OPEN_SLIDE) * open_from();
		step_open_slide(from);
		slide->tween_method(callable_mp(this, &GubbinsBoard::step_open_slide), from, 0.0,
				motion::seconds(motion::Kind::OPEN, motion::Channel::MOVE));
	}
}

void GubbinsBoard::step_open_fade(double alpha) {
	godot::RenderingServer::get_singleton()->canvas_item_set_modulate(content_.rid(),
			godot::Color(1.0f, 1.0f, 1.0f, static_cast<float>(alpha)));
}

void GubbinsBoard::step_open_slide(double offset) {
	godot::RenderingServer::get_singleton()->canvas_item_set_transform(content_.rid(),
			godot::Transform2D(0.0f, godot::Vector2(static_cast<float>(offset), 0.0f)));
}

void GubbinsBoard::settle_motion() {
	// Each runs to its end through its own step, so what shows again is at its end value.
	motion::finish(open_fade_);
	motion::finish(open_slide_);
	for (Row &row : rows_) {
		motion::finish(row.top_motion);
	}
}

void GubbinsBoard::hold_figures() {
	const godot::Viewport *viewport = get_viewport();
	hold_.hold(viewport != nullptr ? viewport->get_viewport_rid() : godot::RID());
}

void GubbinsBoard::resize_to(const godot::Vector2 &size) {
	if (get_size() == size) {
		return;
	}
	resizing_self_ = true;
	set_size(size);
	resizing_self_ = false;
}

void GubbinsBoard::_process(double p_delta) {
	godot::Time *time = godot::Time::get_singleton();
	const int64_t start = static_cast<int64_t>(time->get_ticks_usec());
	work_at(start, static_cast<int64_t>(p_delta * 1'000'000.0));
	const int64_t end = static_cast<int64_t>(time->get_ticks_usec());
	last_self_usec_ = end - start;
	self_time_.add(end, last_self_usec_);
}

void GubbinsBoard::work_at(int64_t now_usec, int64_t frame_usec) {
	if (!active_) {
		return;
	}
	if (catalogue_revision_ != figure_catalogue_revision()) {
		rebuild();
	}
	const FigureContext reading = hold_.context();
	for (RateGroup &group : groups_) {
		if (group.clock.due(now_usec)) {
			for (const godot::Ref<GubbinsSource> &source : group.sources) {
				source->poll(now_usec);
			}
			for (FigureFeed *feed : group.feeds) {
				feed->sample(now_usec, reading, *host_.ptr());
			}
			const auto in_view = static_cast<std::size_t>(std::count_if(group.rows.begin(), group.rows.end(),
					[this](std::uint32_t index) { return rows_[index].in_view; }));
			group.spread.start(in_view, now_usec, group.clock.interval());
		}
		refresh_next(group, group.spread.take(now_usec, frame_usec), reading);
	}
	scroll_graphs();
	on_worked(now_usec, frame_usec);
	if (relayout_) {
		relayout_ = false;
		lay_out();
	}
	flush_text();
}

void GubbinsBoard::refresh_next(RateGroup &group, std::size_t count, const FigureContext &reading) {
	const std::size_t size = group.rows.size();
	for (std::size_t looked = 0; count > 0 && looked < size; ++looked) {
		Row &row = rows_[group.rows[group.cursor]];
		group.cursor = (group.cursor + 1) % size;
		if (!row.in_view) {
			continue;
		}
		if (row.kind() == FigureKind::GRAPH) {
			refresh_graph(row);
		} else {
			refresh_value(row, reading);
		}
		--count;
	}
}

void GubbinsBoard::refresh(Row &row) {
	if (!row.figure.has_value() || row.figure->kind == FigureKind::HEADING) {
		return;
	}
	if (row.figure->kind == FigureKind::GRAPH) {
		refresh_graph(row);
	} else {
		refresh_value(row, hold_.context());
	}
}

const godot::Color &GubbinsBoard::band_colour(logic::Band band) const {
	switch (band) {
		case logic::Band::WARNING:
			return colours_[ROLE_WARNING];
		case logic::Band::BAD:
			return colours_[ROLE_BAD];
		case logic::Band::GOOD:
		case logic::Band::NONE:
			break;
	}
	return colours_[ROLE_TEXT];
}

void GubbinsBoard::refresh_text(Row &row) {
	if (row.feed == nullptr) {
		return;
	}
	// Coloured by the value the feed bands its text by against the row's budget ("Bound by": the judged window's mean
	// frame against the frame's budget), muted while it has none.
	const double banded = row.feed->text_band_value(*row.figure);
	const godot::Color &shown = banded == banded ? band_colour(logic::band_of(banded, row.budget, warning_share_, true)) :
												   colours_[ROLE_TEXT_MUTED];
	if (row.value.show_text(row.feed->text(*row.figure), shown, figure_style_)) {
		++text_writes_;
	}
	row.value.move_to(row.rect.position + godot::Vector2(std::max(0.0f, row.rect.size.x - row.value.width()),
												   text_inset(figure_style_)));
	if (row.value.width() > widest_text_) {
		widest_text_ = row.value.width();
		// A text wider than the column has been: the board lays out again for it (rarely: the width only grows).
		if (widest_text_ > value_width_) {
			update_minimum_size();
			relayout_ = true;
		}
	}
}

void GubbinsBoard::refresh_table(Row &row) {
	const FigureTable *table = row.feed != nullptr ? row.feed->table(*row.figure) : nullptr;
	if (table == nullptr) {
		return;
	}
	const TableCells::Colours shown{ colours_[ROLE_TEXT_MUTED], colours_[ROLE_TEXT], colours_[ROLE_TEXT],
		colours_[ROLE_TEXT_MUTED], colours_[ROLE_TEXT_MUTED] };
	text_writes_ += row.table.show(*table, { label_style_, figure_style_ }, shown);
}

void GubbinsBoard::refresh_value(Row &row, const FigureContext &reading) {
	const Figure &figure = *row.figure;
	if (figure.kind == FigureKind::TABLE) {
		refresh_table(row);
		return;
	}
	if (figure.kind == FigureKind::TEXT) {
		refresh_text(row);
		return;
	}
	const double value = read_figure(figure, reading);
	const godot::Color &shown = band_colour(logic::band_of(value, row.budget, warning_share_, figure.higher_is_worse));
	if (row.value.show_value(value, figure.unit, figure.precision, shown, colours_[ROLE_TEXT_MUTED], figure_style_,
				row.rect.size.x)) {
		++text_writes_;
	}
}

void GubbinsBoard::refresh_graph(Row &row) {
	const GubbinsSampler *sampler = hold_.sampler();
	if (sampler == nullptr) {
		return;
	}
	const Figure &figure = *row.figure;
	draw::GraphFrame frame;
	frame.stacked = figure.style == GraphStyle::STACKED;
	for (std::uint32_t part = 0; part < GubbinsSampler::PART_MAX && frame.series_count < frame.series.size(); ++part) {
		if ((figure.series & (1u << part)) != 0) {
			frame.series[frame.series_count++] = &sampler->history(static_cast<GubbinsSampler::Part>(part));
		}
	}
	float peak = 0.0f;
	if (frame.stacked) {
		peak = stacked_peak(frame);
	} else {
		for (std::size_t series = 0; series < frame.series_count; ++series) {
			peak = std::max(peak, frame.series[series]->peak());
		}
	}
	// A new top eases there from the top drawn now, even part way through easing to the last.
	if (row.scale.update(peak) != row.guides_top) {
		ease_top(row);
	}
	mark_hitches(row, *sampler, frame.series_count > 0 ? frame.series[0]->count() : 0);
	frame.marks = mark_ago_;
	frame.newest = sampler->frame_number();
	frame.smooth = !GubbinsHost::get_installed()->is_motion_reduced();
	row.graph.draw(frame);
}

void GubbinsBoard::update_guides(Row &row) {
	std::array<float, logic::GraphScale::MAX_GRID_LINES> nice{};
	const std::size_t steps = row.scale.grid_lines(nice.data(), nice.size());
	// A graph of times takes its grid from the frame rates a player knows (8.3, 16.7, 33.3 ms); any other its axis's
	// own steps.
	const std::span<const float> preferred = row.figure->unit == logic::ValueUnit::MILLISECONDS ?
			std::span<const float>(draw::FRAME_TIME_GUIDES) :
			std::span<const float>();
	const float budget = std::isfinite(row.budget) ? static_cast<float>(row.budget) : 0.0f;
	row.guides_top = row.scale.top();
	row.guides = draw::choose_guides(row.guides_top, budget, graph_height_, scale_style_.line_height(), preferred,
			std::span<const float>(nice.data(), steps));
	row.graph.set_guides(row.guides);
}

void GubbinsBoard::ease_top(Row &row) {
	const float target = row.scale.top();
	// The guides of the new top at once; their labels follow the eased top to their lines.
	update_guides(row);
	// A graph drawn for the first time takes its top at once: there is nothing on screen to ease from.
	const godot::Ref<godot::Tween> tween = row.shown_top > 0.0f ?
			motion::start(*this, row.top_motion, motion::Kind::GRAPH_SCALE, motion::Channel::MOVE) :
			godot::Ref<godot::Tween>();
	if (tween.is_null()) {
		motion::stop(row.top_motion);
		show_top(row, target);
		return;
	}
	const auto index = static_cast<int64_t>(&row - rows_.data());
	tween->tween_method(callable_mp(this, &GubbinsBoard::step_top).bind(index), row.shown_top, target,
			motion::seconds(motion::Kind::GRAPH_SCALE, motion::Channel::MOVE));
}

void GubbinsBoard::show_top(Row &row, float top) {
	row.shown_top = top;
	row.graph.set_top(top);
	place_guides(row);
}

void GubbinsBoard::step_top(double top, int64_t index) {
	if (index < 0 || index >= static_cast<int64_t>(rows_.size())) {
		return;
	}
	Row &row = rows_[static_cast<std::size_t>(index)];
	if (row.kind() != FigureKind::GRAPH) {
		return;
	}
	show_top(row, static_cast<float>(top));
	// A tween steps after the frame's own work flushed the text, so the labels it moved are sent now, with the top.
	rows_text_.flush();
}

void GubbinsBoard::place_guides(Row &row) {
	const godot::Rect2 area = graph_rect(row);
	const float line = scale_style_.line_height();
	const float right = std::max(0.0f, area.size.x - scaled(DOT_ROOM));
	const godot::Color &muted = colours_[ROLE_TEXT_MUTED];
	// The budget's label in the budget line's colour, so the two read as one; the grid's quiet.
	godot::Color budget = colours_[ROLE_BUDGET_LINE];
	budget.a = 1.0f;
	// The budget's line first, so where two labels would meet it keeps its label and the grid line loses its own.
	constexpr std::size_t LINES = draw::GraphGuides::MAX_GRID + 1;
	std::array<float, LINES> values{};
	std::array<float, LINES> line_y{};
	std::array<float, LINES> label_y{};
	std::array<bool, LINES> shown{};
	for (std::size_t order = 0; order < LINES; ++order) {
		const float value = order == 0 ? row.guides.budget
									   : (order - 1 < row.guides.count ? row.guides.grid[order - 1] : 0.0f);
		const float at = row.shown_top > 0.0f ? area.size.y - value / row.shown_top * area.size.y : 0.0f;
		values[order] = value;
		line_y[order] = at;
		shown[order] = row.in_view && value > 0.0f && at >= 0.0f && at <= area.size.y;
	}
	draw::place_guide_labels(line_y, label_y, shown, line);
	for (std::size_t order = 0; order < LINES; ++order) {
		// The labels are kept grid first, the budget's last.
		draw::TextCell &label = row.guide_labels[order == 0 ? draw::GraphGuides::MAX_GRID : order - 1];
		label.set_visible(shown[order]);
		if (!shown[order]) {
			continue;
		}
		if (label.show_value(values[order], logic::ValueUnit::NONE, draw::guide_precision(values[order]),
					order == 0 ? budget : muted, muted, scale_style_, right)) {
			++text_writes_;
		}
		label.move_to(godot::Vector2(area.position.x, area.position.y + label_y[order]));
	}
}

void GubbinsBoard::mark_hitches(Row &row, const GubbinsSampler &sampler, std::size_t held) {
	mark_ago_.clear();
	row.marks.clear();
	row.marks_newest = sampler.frame_number();
	// The recorder counts frames by the shared sampler: a board reading another (a test's) marks nothing.
	if (hitches_ == nullptr || hitches_->sampler() != &sampler) {
		return;
	}
	// Sized once for the most the recorder keeps, so a hitch recorded later allocates nothing here.
	mark_ago_.reserve(hitches_->most());
	row.marks.reserve(hitches_->most());
	const auto samples = std::min<std::size_t>(held, static_cast<std::size_t>(draw::GraphMaterial::SAMPLES));
	for (const std::int64_t frame : hitches_->frames()) {
		const std::int64_t ago = row.marks_newest - frame;
		if (ago >= 0 && static_cast<std::size_t>(ago) < samples) {
			mark_ago_.push_back(static_cast<std::uint32_t>(ago));
			row.marks.push_back(frame);
		}
	}
}

void GubbinsBoard::scroll_graphs() {
	const GubbinsSampler *sampler = hold_.sampler();
	if (sampler == nullptr) {
		return;
	}
	if (!graphs_.set_newest(sampler->frame_number())) {
		return;
	}
	for (const std::uint32_t index : graph_rows_) {
		rows_[index].graph.resend_drawn();
	}
}

std::int64_t GubbinsBoard::mark_at(const Row &row, const godot::Vector2 &position) const {
	constexpr float REACH_PX = 3.0f;
	constexpr auto SAMPLES = static_cast<float>(draw::GraphMaterial::SAMPLES);
	const godot::Rect2 area = graph_rect(row);
	const float width = area.size.x;
	const float local_x = position.x - area.position.x;
	if (row.marks.empty() || width <= 0.0f || local_x < 0.0f || local_x >= width || position.y < area.position.y ||
			position.y >= area.get_end().y) {
		return -1;
	}
	// The sample under the point, as the shader lays them out: `lag` held back, scrolled `scroll` into them.
	const std::int32_t lag = row.graph.lag();
	const std::int32_t shown = std::max<std::int32_t>(1, draw::GraphMaterial::SAMPLES - lag);
	const std::int32_t first =
			draw::first_sample_of_column(std::floor(local_x), width, shown, std::clamp(row.graph.scroll(), 0, lag));
	const float ago = SAMPLES - 1.0f - static_cast<float>(first);
	const float reach = std::max(1.0f, std::ceil(scaled(REACH_PX) * static_cast<float>(shown) / width));
	std::int64_t nearest = -1;
	float nearest_by = reach + 1.0f;
	for (const std::int64_t frame : row.marks) {
		const float by = std::abs(static_cast<float>(row.marks_newest - frame) - ago);
		if (by <= reach && by < nearest_by) {
			nearest = frame;
			nearest_by = by;
		}
	}
	return nearest;
}

godot::String GubbinsBoard::mark_tooltip(const Row &row, const godot::Vector2 &position) const {
	const std::int64_t frame = mark_at(row, position);
	return frame >= 0 && hitches_ != nullptr ? hitches_->tooltip(frame) : godot::String();
}

void GubbinsBoard::place_row(Row &row, bool in_view) {
	row.in_view = in_view;
	row.label.set_visible(in_view);
	row.value.set_visible(in_view);
	row.graph.set_visible(in_view);
	row.table.set_visible(in_view);
	if (!in_view) {
		if (row.kind() == FigureKind::GRAPH) {
			place_guides(row);
		}
		return;
	}
	const bool heading = row.kind() == FigureKind::HEADING;
	const float swatch = row.swatch >= 0 ? scaled(SWATCH_WIDTH + SWATCH_GAP) : 0.0f;
	row.label.move_to(row.rect.position + godot::Vector2(swatch, heading ? 0.0f : text_inset(label_style_)));
	row.value.move_to(row.rect.position + godot::Vector2(0.0f, text_inset(figure_style_)));
	row.table.place(row.rect, { row_pitch_, text_inset(label_style_), text_inset(figure_style_) });
	if (row.kind() == FigureKind::GRAPH) {
		const godot::Rect2 area = graph_rect(row);
		row.graph.move_to(area.position);
		row.graph.set_size(area.size);
		// Its guides' labels follow the graph; a graph not drawn yet places them at its first top.
		place_guides(row);
	}
	refresh(row);
}

float GubbinsBoard::widest_label() const {
	float widest = 0.0f;
	for (const Row &row : rows_) {
		widest = std::max(widest, row.label.width() + (row.swatch >= 0 ? scaled(SWATCH_WIDTH + SWATCH_GAP) : 0.0f));
	}
	return widest;
}

double GubbinsBoard::get_self_time_mean_usec() const {
	return self_time_.mean_usec(static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
}

int64_t GubbinsBoard::get_self_time_worst_usec() const {
	return self_time_.worst_usec(static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
}

void GubbinsBoard::set_ui_scale(float scale) {
	ERR_FAIL_COND_MSG(!(scale > 0.0f), "GubbinsBoard: the scale must be above 0.");
	ui_scale_ = scale;
	restyle_ = true;
	rebuild();
	update_minimum_size();
}

void GubbinsBoard::set_probes(const godot::Ref<GubbinsProbes> &probes) {
	ERR_FAIL_COND_MSG(active_, "GubbinsBoard: set the probes while the board is hidden.");
	hold_.set_probes(probes);
}

} // namespace gubbins
