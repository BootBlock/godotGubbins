#include "modules/redline/gubbins_board.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <string_view>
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
#include "core/figures/figure_band.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_ui_theme.h"
#include "core/logic/bands.h"
#include "core/motion.h"
#include "core/platform/thread_work.h"
#include "core/text.h"

namespace gubbins {

namespace {

/// The widest value text a row writes, measured once a style to size the value column.
constexpr const char *WIDEST_VALUE = "8,888,888 fps";
/// The widest usual time, and the room for a text, in a card that holds its label and its figure on one line.
constexpr std::string_view WIDEST_TIME = "888.88 ms";
constexpr float TEXT_ROOM = 220.0f;
/// The space between two parts of such a card.
constexpr float PART_GAP = 12.0f;

// The board's spacing and sizes, in its units before its scale, where the theme does not set them.
/// The font sizes of a label, of a section's heading and of a graph's guide labels.
constexpr std::int32_t LABEL_SIZE = 13;
constexpr std::int32_t HEADING_SIZE = 12;
constexpr std::int32_t SCALE_SIZE = 11;
constexpr std::int32_t CARD_FIGURE_SIZE = 17;
constexpr std::int32_t DISPLAY_SIZE = 40;
/// The space under a section's heading and under a graph, to the next row's text, and over a graph in a card.
constexpr float BELOW = 8.0f;
/// The space between two cards, and inside the edge of one where the theme gives it no style box.
constexpr float CARD_GAP = 8.0f;
constexpr float CARD_INSET_X = 12.0f;
constexpr float CARD_INSET_Y = 8.0f;
/// The bar beside a figure that has a budget, and its track as the alpha of the text's colour.
constexpr float METER_WIDTH = 60.0f;
constexpr float METER_HEIGHT = 4.0f;
constexpr float TRACK_ALPHA = 0.1f;
/// The places of the time that a frame gets a mark over.
constexpr int MARKS_PRECISION = 1;
/// The widest label of a graph's scale, and the space between it and the plot.
constexpr std::string_view WIDEST_SCALE = "88.8 ms";
constexpr float SCALE_GAP = 8.0f;
/// The gap between a figure and its unit.
constexpr float UNIT_GAP = 3.0f;
/// A legend swatch before a label, and the gap after it.
constexpr float SWATCH_WIDTH = 8.0f;
constexpr float SWATCH_HEIGHT = 8.0f;
constexpr float SWATCH_GAP = 4.0f;
/// A pin's mark after a label: its radius, and its gap from the label.
constexpr float PIN_RADIUS = 2.0f;
constexpr float PIN_GAP = 6.0f;
/// How far a board slides in from its edge as it opens.
constexpr float OPEN_SLIDE = 12.0f;
/// The OpenType tag of tabular figures (`tnum`).
constexpr std::int64_t TABULAR_FIGURES = 1953396077;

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
	own_text_.create(content_.rid(), texts_);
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

void GubbinsBoard::on_font_changed() {
	if (restyle_) {
		return;
	}
	restyle_ = true;
	dirty_ = true;
	// Later in the frame, when the fonts that are made from this one have heard of the change too.
	callable_mp(this, &GubbinsBoard::rebuild).call_deferred();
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
	look.headroom = colours_[ROLE_GRAPH_FILL];
	look.budget = colours_[ROLE_BUDGET_LINE];
	look.grid = colours_[ROLE_GRAPH_GRID];
	look.marker = colours_[ROLE_BAD];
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
	// Also while the board is hidden: what it drew and kept is of the old glyphs then too.
	rebind_changed(heard_font_, font, callable_mp(this, &GubbinsBoard::on_font_changed), true);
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
	section_gap_ = constant_or("section_gap", rhythm.section_gap);
	frame_ = box_or_none("panel", get_class());
	padding_ = frame_.is_valid() ? frame_->get_content_margin(godot::SIDE_LEFT) : default_padding();
	read_cards(font, figures);
	// Measured the way the values are drawn, so the column fits them exactly.
	value_width_ = figure_style_.value_width(WIDEST_VALUE);
	gutter_ = std::ceil(scale_style_.value_width(WIDEST_SCALE) + scaled(SCALE_GAP));
	read_own_theme();
	restyle_ = false;
}

void GubbinsBoard::read_cards(const godot::Ref<godot::Font> &labels, const godot::Ref<godot::Font> &figures) {
	const std::int32_t small = scaled_size(font_size_or("heading_font_size", HEADING_SIZE));
	const std::int32_t card_size = scaled_size(font_size_or("card_figure_size", CARD_FIGURE_SIZE));
	caption_style_.set(labels, small);
	card_figure_style_.set_figures(figures, card_size, labels, scaled(UNIT_GAP));
	display_style_.set_figures(font_or("display_font", figures), scaled_size(font_size_or("display_font_size", DISPLAY_SIZE)), labels, 0.0f);
	display_unit_style_.set(labels, card_size);
	badge_style_.set(heading_style_.font, small);
	const godot::Ref<godot::Theme> theme = suite_theme();
	constexpr std::array<PaletteRole, 4> ROLE_OF_BAND{ ROLE_TEXT_MUTED, ROLE_GOOD, ROLE_WARNING, ROLE_BAD };
	for (std::size_t state = 0; state < badges_.size(); ++state) {
		const PaletteRole role = ROLE_OF_BAND[static_cast<std::size_t>(logic::band_of(static_cast<logic::FrameState>(state)))];
		const godot::StringName type = GubbinsUiTheme::badge_type(role);
		badges_[state].box = box_or_none("normal", type);
		badges_[state].text = theme.is_valid() && theme->has_color("font_color", type) ? theme->get_color("font_color", type) : colours_[role];
	}
	card_box_ = box_or_none("panel", GubbinsUiTheme::TYPE_CARD);
	const godot::Vector2 inset = card_box_.is_valid() ? card_box_->get_offset() : godot::Vector2(CARD_INSET_X, CARD_INSET_Y);
	dress_ = RowDress{
		.cards = wears_cards(),
		.row_pitch = row_pitch_,
		.graph_height = constant_or("graph_height", default_rhythm().graph_height),
		.card_inset = (inset * ui_scale_).round(),
		.card_gap = constant_or("card_gap", CARD_GAP),
		.label_line = label_style_.line_height(),
		.value_line = figure_style_.line_height(),
		.card_label_line = std::ceil(caption_style_.line_height()),
		.card_value_line = std::ceil(card_figure_style_.line_height()),
		.heading_line = heading_style_.line_height(),
		.below = scaled(BELOW),
		.meter_height = std::round(scaled(METER_HEIGHT)),
		.meter_width = scaled(METER_WIDTH),
		.part_gap = scaled(PART_GAP),
	};
}

float GubbinsBoard::text_inset(const draw::TextStyle &style) const {
	return std::floor(std::max(0.0f, row_pitch_ - style.line_height()) * 0.5f);
}

float GubbinsBoard::space_above(const Row &row, bool first) const {
	return row.kind() == FigureKind::HEADING && !first ? section_gap_ : 0.0f;
}

float GubbinsBoard::row_height(const Row &row) const {
	if (row.kind() == FigureKind::SUMMARY) {
		return FrameSummary::height(summary_wear());
	}
	return dress_.height(row.kind(), row.kind() == FigureKind::TABLE ? row.table.slots() : 0);
}

void GubbinsBoard::build() {
	// A graph's tween steps its row by index: none may outlive the rows it steps.
	for (Row &row : rows_) {
		motion::stop(row.top_motion);
	}
	rows_.clear();
	bars_.clear();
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
		rows_text_.create(parent, texts_);
		row_marks_.create(parent);
		cards_.create(parent);
		bars_.create(parent, DRAW_BARS);
		godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(cards_.rid(), DRAW_CARDS);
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
					row.judges_frame = row.figure->budget == godot::StringName("frame_ms");
				}
				row.feed = hold_.need(*row.figure, *host_.ptr());
			}
			if (row.figure->kind == FigureKind::GRAPH) {
				++graphs;
				// Its scale is drawn by its guides' labels, so its own row shows no value.
				row.graph.create(rows_text_, row.budget);
				if (dress_.cards) {
					row.limit.create(rows_text_);
					row.longest.create(rows_text_);
				}
			} else if (row.figure->kind == FigureKind::TABLE) {
				row.table.create(rows_text_, static_cast<std::size_t>(row.figure->table_lines),
						static_cast<std::size_t>(row.figure->table_columns));
				widest_text_ = std::max(widest_text_,
						scaled(TableCells::NAME_WIDTH) +
								TableCells::column_width(figure_style_) * static_cast<float>(row.figure->table_columns));
				// Its headings are its label.
				label_text = godot::String();
			} else if (row.figure->kind == FigureKind::SUMMARY) {
				row.summary = std::make_unique<FrameSummary>();
				row.summary->create(rows_text_, bars_, parent, hold_, *host_.ptr());
				// It writes its own label.
				label_text = godot::String();
			} else if (row.figure->kind != FigureKind::HEADING) {
				row.value.create(rows_text_);
				if (has_meter(*row.figure, row.budget)) {
					row.meter.create(bars_);
					row.limit.create(rows_text_);
				}
			}
		}
		// A heading is quiet, smaller and heavier than a label, never coloured: the figures carry the colour.
		const bool heading = row.figure.has_value() && row.figure->kind == FigureKind::HEADING;
		if (!label_text.is_empty() &&
				row.label.show_text(label_text, label_colour, heading ? heading_style_ : row_label_style())) {
			++text_writes_;
		}
		row.whole_label = label_text;
		row.whole_label_width = row.label.width();
		rows_.push_back(std::move(row));
	}
	// A layer of samples a graph, the array made again only when the count changed.
	graphs_.set_layers(graphs);
	std::uint32_t layer = 0;
	graph_rows_.clear();
	for (std::size_t index = 0; index < rows_.size(); ++index) {
		if (rows_[index].kind() == FigureKind::GRAPH) {
			rows_[index].graph.attach(parent, DRAW_GRAPHS, graphs_, layer++);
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

bool GubbinsBoard::has_meter(const Figure &figure, double budget) const {
	return dress_.cards && figure.kind == FigureKind::VALUE && figure.higher_is_worse && budget > 0.0;
}

void GubbinsBoard::prepare_items(const godot::PackedStringArray &ids) {
	const std::uint64_t style = row_label_style().revision;
	if (prepared_style_ == style && prepared_catalogue_ == catalogue_revision_ && prepared_ids_ == ids) {
		return;
	}
	prepared_ids_ = ids;
	prepared_style_ = style;
	prepared_catalogue_ = catalogue_revision_;
	next_prepared_ = 0;
	pending_texts_.clear();
}

void GubbinsBoard::list_texts(const godot::String &id) {
	const std::optional<Figure> figure = resolve_figure(utf8_of(id), *host_.ptr());
	if (!figure.has_value() || figure->kind == FigureKind::TABLE || figure->kind == FigureKind::SUMMARY) {
		return;
	}
	pending_texts_.push_back({ figure->label, figure->kind == FigureKind::HEADING ? &heading_style_ : &row_label_style() });
	const double budget = figure->budget.is_empty() ? 0.0 : host_->budget(figure->budget, host_->tier_name());
	if (has_meter(*figure, budget)) {
		pending_texts_.push_back({ budget_text(*figure, budget), &caption_style_ });
	}
}

void GubbinsBoard::prepare_texts() {
	const godot::Time *clock = godot::Time::get_singleton();
	const std::uint64_t start = clock->get_ticks_usec();
	const auto has_time = [clock, start] { return clock->get_ticks_usec() - start < static_cast<std::uint64_t>(PREPARE_USEC); };
	if (tables_wait_) {
		tables_wait_ = false;
		for (Row &row : rows_) {
			while (row.awaits_texts && row.in_view && has_time()) {
				refresh_table(row);
			}
			tables_wait_ = tables_wait_ || (row.awaits_texts && row.in_view);
		}
		return;
	}
	while ((next_prepared_ < prepared_ids_.size() || !pending_texts_.empty()) && has_time()) {
		if (pending_texts_.empty()) {
			list_texts(prepared_ids_[next_prepared_++]);
			continue;
		}
		texts_.shape(pending_texts_.back().text, *pending_texts_.back().style);
		pending_texts_.pop_back();
	}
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
	draw_cards();
	draw_row_marks();
	flush_text();
}

const draw::TextStyle &GubbinsBoard::row_label_style() const {
	return dress_.cards ? caption_style_ : label_style_;
}

FrameSummary::Wear GubbinsBoard::summary_wear() const {
	return { caption_style_, figure_style_, display_style_, display_unit_style_, badge_style_, colours_, badges_, ui_scale_ };
}

void GubbinsBoard::draw_cards() {
	if (!cards_.exists()) {
		return;
	}
	godot::RenderingServer::get_singleton()->canvas_item_clear(cards_.rid());
	for (const Row &row : rows_) {
		if (row.in_view && card_box_.is_valid() && dress_.in_card(row.kind())) {
			card_box_->draw(cards_.rid(), row.rect);
		}
	}
}

void GubbinsBoard::draw_row_marks() {
	if (!row_marks_.exists()) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_clear(row_marks_.rid());
	const godot::Ref<GubbinsPins> pins = marks_pins() ? get_pins() : godot::Ref<GubbinsPins>();
	for (const Row &row : rows_) {
		if (!row.in_view) {
			continue;
		}
		const godot::Vector2 at = places_of(row).label;
		const float middle = std::round(row_label_style().line_height() * 0.5f);
		if (row.swatch >= 0) {
			const float height = scaled(SWATCH_HEIGHT);
			server->canvas_item_add_rect(row_marks_.rid(),
					godot::Rect2(at.x, at.y + middle - std::floor(height * 0.5f), scaled(SWATCH_WIDTH), height),
					colours_[static_cast<std::size_t>(ROLE_GRAPH_LINE + row.swatch)]);
		}
		if (pins.is_valid() && row.figure.has_value() && row.kind() != FigureKind::HEADING &&
				row.kind() != FigureKind::SUMMARY && pins->has(row.id)) {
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
	bars_.flush();
}

int64_t GubbinsBoard::get_draw_item_count() const {
	// The content and the background, and the rows' cards, bars and marks once the rows are built.
	auto count = static_cast<int64_t>(2 + (row_marks_.exists() ? 3 : 0) + rows_text_.item_count() +
			own_text_.item_count());
	for (const Row &row : rows_) {
		count += (row.label.owns_item() ? 1 : 0) + (row.value.owns_item() ? 1 : 0) + row.graph.item_count() +
				row.table.own_items() + (row.summary != nullptr ? row.summary->item_count() : 0);
	}
	return count + own_draw_item_count();
}

godot::PackedInt32Array GubbinsBoard::get_graph_scrolls() const {
	godot::PackedInt32Array scrolls;
	for (const std::uint32_t index : graph_rows_) {
		const Row &row = rows_[index];
		if (row.in_view) {
			scrolls.push_back(row.graph.strip().lag());
			scrolls.push_back(row.graph.strip().scroll());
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
	const auto now = static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	const thread_work::Mark start = thread_work::mark();
	work_at(now, static_cast<int64_t>(p_delta * 1'000'000.0));
	last_self_usec_ = thread_work::usec_since(start);
	self_time_.add(now, last_self_usec_);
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
			pace_ = read_pace(reading, *host_.ptr());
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
	prepare_texts();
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
	// The verdict has a window of its own, which can be held already while the mean of the sampler still has slow frames.
	const bool waits = row.judges_frame && logic::held_by_cap(banded, pace_.cap_ms);
	const logic::Band band = waits ? logic::Band::NONE : logic::band_of(banded, row.budget, warning_share_, true);
	const godot::Color &shown = banded == banded ? band_colour(band) : colours_[ROLE_TEXT_MUTED];
	const RowDress::Places places = places_of(row);
	// A card keeps its width and cuts the text; on a line the column grows to hold it.
	const godot::String &told = row.feed->text(*row.figure);
	if (dress_.cards && row.text.whole != told) {
		// The card takes its two-line form for a text that its line is too short for, and keeps it: the width only grows.
		const float width = texts_.shape(told, figure_style_).width;
		if (width > row.widest_text) {
			row.widest_text = width;
			relayout_ = relayout_ || (row.form == CardForm::LINE && line_card_width(row) > row.rect.size.x);
		}
	}
	const float beside = row.form == CardForm::LINE ? row.label.width() + dress_.part_gap : 0.0f;
	const godot::String &text = dress_.cards ? row.text.fit(texts_, told, figure_style_, places.value_width - beside) : told;
	if (row.value.show_text(text, shown, figure_style_)) {
		++text_writes_;
	}
	if (dress_.cards) {
		const float across = places.value_at_right ? places.value_width - row.value.width() : 0.0f;
		row.value.move_to(places.value + godot::Vector2(std::floor(across), std::floor((dress_.card_value_line - dress_.value_line) * 0.5f)));
		return;
	}
	row.value.move_to(places.value + godot::Vector2(std::max(0.0f, places.value_width - row.value.width()), 0.0f));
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
	const TableCells::Styles styles{ label_style_, figure_style_ };
	// The first texts of a table are many, so they are shaped over some frames, and the table then shows all at once.
	row.awaits_texts = !row.table.prepare(*table, styles);
	if (row.awaits_texts) {
		tables_wait_ = true;
		return;
	}
	const TableCells::Colours shown{ colours_[ROLE_TEXT_MUTED], colours_[ROLE_TEXT], colours_[ROLE_TEXT],
		colours_[ROLE_TEXT_MUTED], colours_[ROLE_TEXT_MUTED] };
	const std::int32_t slots = row.table.slots();
	text_writes_ += row.table.show(*table, styles, shown);
	relayout_ = relayout_ || row.table.slots() != slots;
}

void GubbinsBoard::refresh_value(Row &row, const FigureContext &reading) {
	const Figure &figure = *row.figure;
	if (row.summary != nullptr) {
		text_writes_ += row.summary->refresh(reading, { pace_, warning_share_ }, summary_wear());
		return;
	}
	if (figure.kind == FigureKind::TABLE) {
		refresh_table(row);
		return;
	}
	if (figure.kind == FigureKind::TEXT) {
		refresh_text(row);
		return;
	}
	const double value = read_figure(figure, reading);
	const logic::Band band = figure_band(figure, value, row.budget, warning_share_, pace_, reading);
	if (show_row_value(row, value, band_colour(band), band)) {
		++text_writes_;
	}
}

bool GubbinsBoard::show_row_value(Row &row, double value, const godot::Color &shown, logic::Band band) {
	const Figure &figure = *row.figure;
	const godot::Color &muted = colours_[ROLE_TEXT_MUTED];
	if (!dress_.cards) {
		return row.value.show_value(value, figure.unit, figure.precision, shown, muted, figure_style_, row.rect.size.x);
	}
	const RowDress::Places places = places_of(row);
	const float right = places.value_at_right ? places.value_width : 0.0f;
	const bool wrote = row.value.show_value(value, figure.unit, figure.precision, shown, muted, card_figure_style_, right);
	// A figure under its label starts at the left edge, whatever its width.
	row.value.move_to(places.value + godot::Vector2(places.value_at_right ? 0.0f : row.value.width(), 0.0f));
	if (row.meter.exists()) {
		godot::Color track = colours_[ROLE_TEXT];
		track.a *= TRACK_ALPHA;
		// A value that nobody judges is no praise, so its bar is not in the colour of a good one.
		const godot::Color &fill = band == logic::Band::GOOD ? colours_[ROLE_ACCENT] : band == logic::Band::NONE ? muted : shown;
		row.meter.show(places.meter, value, row.budget, band == logic::Band::BAD, { track, fill, colours_[ROLE_TEXT], ui_scale_ });
		const bool unjudged = band == logic::Band::NONE && std::isfinite(value);
		const LimitNote note = unjudged && figure.is_frame_time() ? LimitNote::AT_CAP :
				unjudged										  ? LimitNote::WITH_WAIT :
																	LimitNote::BUDGET;
		if (note != row.limit_note) {
			row.limit_note = note;
			show_limit(row);
		}
		// A value too long to stand beside its budget keeps the line. The tooltip tells the budget too.
		row.limit.set_visible(row.value.width() + dress_.part_gap + row.limit.width() <= places.value_width);
	}
	return wrote;
}

void GubbinsBoard::refresh_graph(Row &row) {
	const GubbinsSampler *sampler = hold_.sampler();
	if (sampler == nullptr) {
		return;
	}
	// A newly installed host counts at once, before the board binds to it.
	const bool smooth = !GubbinsHost::get_installed()->is_motion_reduced();
	if (row.graph.draw(*row.figure, *sampler, hitches_, smooth)) {
		// A new top eases there from the top drawn now, even part way through easing to the last.
		ease_top(row);
	}
	const double over_ms = hitches_ != nullptr ? hitches_->over_ms() : 0.0;
	const std::int64_t marks_over = logic::quantise(over_ms, logic::ValueUnit::MILLISECONDS, MARKS_PRECISION);
	const std::int64_t marks_longest = logic::quantise(row.graph.longest_mark_ms(), logic::ValueUnit::MILLISECONDS, MARKS_PRECISION);
	if (dress_.cards && (marks_over != row.marks_over || marks_longest != row.marks_longest)) {
		row.marks_over = marks_over;
		row.marks_longest = marks_longest;
		show_marks_limit(row);
	}
}

BoardGraph::Wear GubbinsBoard::graph_wear() const {
	godot::Color budget = colours_[ROLE_BUDGET_LINE];
	budget.a = 1.0f;
	return { scale_style_, colours_[ROLE_TEXT_MUTED], budget, gutter_ };
}

void GubbinsBoard::ease_top(Row &row) {
	const float target = row.graph.target_top();
	// The guides of the new top at once; their labels follow the eased top to their lines.
	row.graph.choose_guides(row.figure->unit, graph_wear());
	// A graph drawn for the first time takes its top at once: there is nothing on screen to ease from.
	const godot::Ref<godot::Tween> tween = row.graph.shown_top() > 0.0f ?
			motion::start(*this, row.top_motion, motion::Kind::GRAPH_SCALE, motion::Channel::MOVE) :
			godot::Ref<godot::Tween>();
	if (tween.is_null()) {
		motion::stop(row.top_motion);
		show_top(row, target);
		return;
	}
	const auto index = static_cast<int64_t>(&row - rows_.data());
	tween->tween_method(callable_mp(this, &GubbinsBoard::step_top).bind(index), row.graph.shown_top(), target,
			motion::seconds(motion::Kind::GRAPH_SCALE, motion::Channel::MOVE));
}

void GubbinsBoard::show_top(Row &row, float top) {
	text_writes_ += row.graph.show_top(top, graph_wear());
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

godot::String GubbinsBoard::mark_tooltip(const Row &row, const godot::Vector2 &position) const {
	const std::int64_t frame = row.graph.mark_at(position, ui_scale_);
	return frame >= 0 && hitches_ != nullptr ? hitches_->tooltip(frame) : godot::String();
}

void GubbinsBoard::place_row(Row &row, bool in_view) {
	row.in_view = in_view;
	row.label.set_visible(in_view);
	row.value.set_visible(in_view);
	row.table.set_visible(in_view);
	const RowDress::Places places = places_of(row);
	if (row.kind() == FigureKind::GRAPH) {
		// A graph not drawn yet places its labels at its first top.
		text_writes_ += row.graph.place(places.graph, in_view, graph_wear());
	}
	if (row.summary != nullptr) {
		text_writes_ += row.summary->place(row.rect, in_view, summary_wear());
	}
	if (!in_view) {
		if (row.meter.exists()) {
			row.meter.hide();
			row.limit.set_visible(false);
		} else if (row.kind() == FigureKind::GRAPH && dress_.cards) {
			row.limit.set_visible(false);
			row.longest.set_visible(false);
		}
		return;
	}
	const float swatch = row.swatch >= 0 ? scaled(SWATCH_WIDTH + SWATCH_GAP) : 0.0f;
	if (dress_.cards) {
		const float meter = row.meter.exists() ? places.meter.size.x + dress_.part_gap : 0.0f;
		show_label(row, places.label_width - meter - swatch - scaled(PIN_GAP + PIN_RADIUS * 2.0f));
	}
	if (row.meter.exists()) {
		show_limit(row);
	}
	row.label.move_to(places.label + godot::Vector2(swatch, 0.0f));
	if (row.kind() == FigureKind::GRAPH && dress_.cards) {
		show_marks_limit(row);
	}
	row.value.move_to(places.value);
	row.table.place(places.table, { row_pitch_, text_inset(label_style_), text_inset(figure_style_) });
	refresh(row);
}

void GubbinsBoard::show_label(Row &row, float room) {
	if (row.whole_label.is_empty()) {
		return;
	}
	const draw::TextStyle &style = row.kind() == FigureKind::HEADING ? heading_style_ : row_label_style();
	// The whole label was measured when it was made, so one that fits is not measured again.
	if (row.whole_label_width <= room) {
		row.label_fit = { row.whole_label, row.whole_label, room };
	}
	if (row.label.show_text(row.label_fit.fit(texts_, row.whole_label, style, room), row.label.colour(), style)) {
		++text_writes_;
	}
}

const godot::String &GubbinsBoard::FittedText::fit(draw::ShapedTexts &texts, const godot::String &text, const draw::TextStyle &style, float width) {
	if (whole != text || room != width) {
		whole = text;
		room = width;
		fitted = texts.cut(text, style, width, draw::Cut::END);
	}
	return fitted;
}

float GubbinsBoard::card_width(const Row &row) const {
	const float marks = scaled(PIN_GAP + PIN_RADIUS * 2.0f) + (row.swatch >= 0 ? scaled(SWATCH_WIDTH + SWATCH_GAP) : 0.0f);
	const float meter = row.meter.exists() ? dress_.meter_width + dress_.part_gap : 0.0f;
	return std::ceil(row.whole_label_width + marks + meter) + dress_.card_inset.x * 2.0f;
}

float GubbinsBoard::line_card_width(const Row &row) const {
	switch (row.kind()) {
		case FigureKind::VALUE:
			// A figure with a meter keeps two lines, so the cards of a narrow panel look alike.
			return row.meter.exists() ? 0.0f : card_width(row) + dress_.part_gap + value_room(row);
		case FigureKind::TEXT:
			return card_width(row) + dress_.part_gap + std::max(scaled(TEXT_ROOM), row.widest_text);
		default:
			return 0.0f;
	}
}

godot::String GubbinsBoard::budget_text(const Figure &figure, double budget) const {
	return host_->translate_filled("max {budget}", { { "budget", value_text(budget, figure.unit, figure.precision) } });
}

void GubbinsBoard::show_limit(Row &row) {
	const godot::String told = row.limit_note == LimitNote::AT_CAP ? host_->translate("at the cap") :
			row.limit_note == LimitNote::WITH_WAIT				   ? host_->translate("includes a wait") :
																	 budget_text(row);
	text_writes_ += row.limit.show_text(told, colours_[ROLE_TEXT_MUTED], caption_style_) ? 1 : 0;
	const RowDress::Places places = places_of(row);
	const float down = std::round((dress_.card_value_line - caption_style_.line_height()) * 0.5f);
	row.limit.move_to(places.value + godot::Vector2(std::floor(places.value_width - row.limit.width()), down));
}

void GubbinsBoard::show_marks_limit(Row &row) {
	if (row.marks_over <= 0) {
		row.limit.set_visible(false);
		row.longest.set_visible(false);
		return;
	}
	const godot::String over = time_text(hitches_ != nullptr ? hitches_->over_ms() : 0.0, MARKS_PRECISION);
	text_writes_ += row.limit.show_text(host_->translate_filled("marked over {time}", { { "time", over } }), colours_[ROLE_TEXT_MUTED], caption_style_) ? 1 : 0;
	const RowDress::Places places = places_of(row);
	const float least = row.label.width() + dress_.part_gap;
	const float limit_from = std::floor(places.label_width - row.limit.width());
	row.limit.move_to(places.label + godot::Vector2(limit_from, 0.0f));
	// What has no room beside the name is left out, first the longest frame and then the limit. The tooltip tells both.
	row.limit.set_visible(least <= limit_from);
	if (row.marks_longest <= 0) {
		row.longest.set_visible(false);
		return;
	}
	// In the colour of the marks.
	text_writes_ += row.longest.show_text(host_->translate_filled("longest {time}", { { "time", longest_mark_text(row) } }), colours_[ROLE_BAD], caption_style_) ? 1 : 0;
	const float longest_from = std::floor(limit_from - dress_.part_gap - row.longest.width());
	row.longest.move_to(places.label + godot::Vector2(longest_from, 0.0f));
	row.longest.set_visible(least <= longest_from);
}

godot::String GubbinsBoard::longest_mark_text(const Row &row) const {
	return time_text(row.graph.longest_mark_ms(), MARKS_PRECISION);
}

godot::String GubbinsBoard::told_value(const Row &row) const {
	if (row.summary != nullptr) {
		return row.summary->state_text();
	}
	switch (row.kind()) {
		case FigureKind::VALUE: {
			const double value = read_figure(*row.figure, hold_.context());
			return std::isnan(value) ? host_->translate("not measured") : value_text(value, row.figure->unit, row.figure->precision);
		}
		case FigureKind::TEXT:
			return row.feed != nullptr ? row.feed->text(*row.figure) : godot::String();
		default:
			return godot::String();
	}
}

godot::String GubbinsBoard::marks_text(const Row &row) const {
	const double over_ms = hitches_ != nullptr ? hitches_->over_ms() : 0.0;
	if (!(over_ms > 0.0)) {
		return {};
	}
	const godot::String longest = row.marks_longest > 0 ?
			godot::String("\n\n") + host_->translate_filled("The longest marked frame in this graph took {time}.", { { "time", longest_mark_text(row) } }) :
			godot::String();
	return host_->translate_filled("A frame longer than {time} gets a red mark, with a column up to its whole time or to the top of the graph. Time above the parts is in none of them, for example a wait. The limit follows the frames before. Of long frames in a row, the longest gets the mark, and only the last {count} marks stay.",
								   { { "time", value_text(over_ms, logic::ValueUnit::MILLISECONDS, MARKS_PRECISION) }, { "count", godot::String::num_int64(static_cast<std::int64_t>(hitches_->most())) } }) +
			longest;
}

float GubbinsBoard::value_room(const Row &row) const {
	const bool time = row.figure.has_value() && row.figure->unit == logic::ValueUnit::MILLISECONDS;
	return std::ceil(card_figure_style_.value_width(time ? WIDEST_TIME : std::string_view(WIDEST_VALUE)));
}

RowDress::Places GubbinsBoard::places_of(const Row &row) const {
	return dress_.places(row.kind(), row.rect, row.form);
}

float GubbinsBoard::widest_label() const {
	float widest = 0.0f;
	for (const Row &row : rows_) {
		widest = std::max(widest, row.label.width() + (row.swatch >= 0 ? scaled(SWATCH_WIDTH + SWATCH_GAP) : 0.0f));
	}
	return widest;
}

logic::SelfTime::Costs GubbinsBoard::self_costs() const {
	return self_time_.costs(static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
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
