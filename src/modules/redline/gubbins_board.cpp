#include "modules/redline/gubbins_board.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/changed_signal.h"
#include "core/gubbins_modules.h"
#include "core/logic/bands.h"
#include "core/text.h"

namespace gubbins {

namespace {

/// The widest value text a row writes, measured once a style to size the value column.
constexpr const char *WIDEST_VALUE = "8,888,888 fps";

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
	ClassDB::bind_method(D_METHOD("get_self_time_mean_usec"), &GubbinsBoard::get_self_time_mean_usec);
	ClassDB::bind_method(D_METHOD("get_self_time_worst_usec"), &GubbinsBoard::get_self_time_worst_usec);
	ClassDB::bind_method(D_METHOD("get_last_self_time_usec"), &GubbinsBoard::get_last_self_time_usec);
	ClassDB::bind_method(D_METHOD("get_text_writes"), &GubbinsBoard::get_text_writes);
	ClassDB::bind_method(D_METHOD("get_row_count"), &GubbinsBoard::get_row_count);
	ClassDB::bind_method(D_METHOD("get_draw_item_count"), &GubbinsBoard::get_draw_item_count);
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
	background_.create(get_canvas_item());
	// The engine orders an item's children by draw index with an unstable sort, so siblings sharing the default index
	// (the background and a board's cells, more than 16 of them in an overlay) can swap and lay the background over the
	// text. A lower index keeps it under every sibling, the board's child nodes included.
	godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(background_.rid(), -1);
	own_text_.create(get_canvas_item());
}

GubbinsBoard::~GubbinsBoard() {
	if (active_) {
		show_sources(false);
		let_go_of_probes();
	}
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
		// Still inactive here, so the items it sets only mark the board for the build below.
		on_activating();
	}
	active_ = should;
	if (active_) {
		if (dirty_ || !built_ || sources_revision_ != figure_sources_revision() ||
				host_ != GubbinsHost::get_installed()) {
			build();
		}
		hold_probes();
		show_sources(true);
		for (RateGroup &group : groups_) {
			group.clock.reset();
		}
		// A span the board was hidden for never counts towards a verdict.
		if (bound_by_.has_value()) {
			bound_by_->restart();
		}
		set_process(true);
	} else {
		set_process(false);
		show_sources(false);
		let_go_of_probes();
	}
	listen_to_changed(host_, callable_mp(this, &GubbinsBoard::on_host_changed), active_);
	listen_to_changed(get_pins(), callable_mp(this, &GubbinsBoard::relay_pins_changed), active_);
	on_active_changed(active_);
}

void GubbinsBoard::show_sources(bool shown) {
	for (RateGroup &group : groups_) {
		for (const godot::Ref<GubbinsSource> &source : group.sources) {
			if (shown) {
				source->acquire_shown();
			} else {
				source->release_shown();
			}
		}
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
	show_sources(false);
	build();
	hold_probes();
	show_sources(true);
}

void GubbinsBoard::on_host_changed() {
	rebuild();
}

void GubbinsBoard::relay_pins_changed() {
	on_pins_changed();
}

void GubbinsBoard::set_pins(const godot::Ref<GubbinsPins> &pins) {
	// No pins means the shared set, so a board always has pins to listen to.
	const godot::Ref<GubbinsPins> next = pins.is_valid() ? pins : GubbinsPins::get_shared();
	if (rebind_changed(pins_, next, callable_mp(this, &GubbinsBoard::relay_pins_changed), active_) && active_) {
		on_pins_changed();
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
	if (shown) {
		server->canvas_item_add_rect(background_.rid(), godot::Rect2(godot::Vector2(), size), colour(ROLE_BACKGROUND));
	}
}

void GubbinsBoard::read_host() {
	// A board builds only while it works, so it listens to the host it reads.
	rebind_changed(host_, GubbinsHost::get_installed(), callable_mp(this, &GubbinsBoard::on_host_changed), active_);
	for (std::size_t role = 0; role < ROLE_MAX; ++role) {
		colours_[role] = host_->colour(string_of(DEFAULT_PALETTE[role].role));
	}
	draw::GraphColours graph_colours;
	graph_colours.series = { colours_[ROLE_GRAPH_LINE], colours_[ROLE_GRAPH_LINE_2], colours_[ROLE_GRAPH_LINE_3] };
	graph_colours.fill = colours_[ROLE_GRAPH_FILL];
	graph_colours.budget = colours_[ROLE_BUDGET_LINE];
	graph_colours.grid = colours_[ROLE_GRAPH_GRID];
	graph_colours.background = godot::Color(0.0f, 0.0f, 0.0f, 0.0f);
	graphs_.set_colours(graph_colours);
	warning_share_ = host_->warning_share();

	style_.set(get_theme_font("font"),
			std::max(1, static_cast<int32_t>(
								std::lround(static_cast<float>(get_theme_font_size("font_size")) * ui_scale_))));
	line_height_ = style_.font.is_valid() ? static_cast<float>(style_.font->get_height(style_.size)) : 0.0f;
	// Measured the way the values are drawn, so the column fits them exactly.
	value_width_ = style_.value_width(WIDEST_VALUE);
}

void GubbinsBoard::build() {
	rows_.clear();
	groups_.clear();
	bound_by_.reset();
	widest_text_ = 0.0f;
	read_host();
	const godot::StringName tier = host_->tier_name();
	const godot::RID parent = rows_parent();
	if (!rows_text_.exists()) {
		rows_text_.create(parent);
	}
	std::size_t graphs = 0;
	rows_.reserve(static_cast<std::size_t>(items_.size()));
	for (int64_t index = 0; index < items_.size(); ++index) {
		Row row;
		row.id = items_[index];
		row.figure = resolve_figure(utf8_of(row.id), *host_.ptr());
		row.budget = std::numeric_limits<double>::quiet_NaN();
		row.label.create(rows_text_);
		godot::Color label_colour = colours_[ROLE_TEXT_MUTED];
		godot::String label_text;
		if (!row.figure.has_value()) {
			label_text = row.id + " ?";
			label_colour = colours_[ROLE_BAD];
		} else {
			label_text = row.figure->label;
			if (row.figure->kind == FigureKind::HEADING) {
				label_colour = colours_[ROLE_ACCENT];
			} else {
				row.value.create(rows_text_);
				if (!row.figure->budget.is_empty()) {
					row.budget = host_->budget(row.figure->budget, tier);
				}
			}
			if (row.figure->kind == FigureKind::GRAPH) {
				++graphs;
				row.scale.set_floor(std::isfinite(row.budget) && row.budget > 0.0 ? static_cast<float>(row.budget) :
																					  1.0f);
			}
		}
		if (row.label.show_text(label_text, label_colour, style_)) {
			++text_writes_;
		}
		rows_.push_back(std::move(row));
	}
	// A layer of samples a graph, the array made again only when the count changed.
	graphs_.set_layers(graphs);
	std::uint32_t layer = 0;
	for (Row &row : rows_) {
		if (row.kind() == FigureKind::GRAPH) {
			row.graph.create(parent, DRAW_GRAPHS, graphs_, layer++);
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
		const auto add_source = [&group](const godot::Ref<GubbinsSource> &source) {
			if (source.is_valid() && std::find(group->sources.begin(), group->sources.end(), source) == group->sources.end()) {
				group->sources.push_back(source);
			}
		};
		add_source(row.figure->source_object);
		if (row.figure->needs_bound_by()) {
			if (!bound_by_.has_value()) {
				bound_by_.emplace();
				bound_by_->build(*host_.ptr());
			}
			// The host rows the verdict reads are polled with the rows that show it.
			group->feeds_bound_by = true;
			for (const godot::Ref<GubbinsSource> &source : bound_by_->sources()) {
				add_source(source);
			}
		}
	}
	sources_revision_ = figure_sources_revision();
	built_ = true;
	dirty_ = false;
	on_built();
	lay_out();
}

void GubbinsBoard::lay_out() {
	place_rows();
	flush_text();
}

void GubbinsBoard::flush_text() {
	rows_text_.flush();
	own_text_.flush();
}

int64_t GubbinsBoard::get_draw_item_count() const {
	auto count = static_cast<int64_t>(1 + rows_text_.item_count() + own_text_.item_count());
	for (const Row &row : rows_) {
		count += (row.label.owns_item() ? 1 : 0) + (row.value.owns_item() ? 1 : 0) + (row.graph.exists() ? 1 : 0);
	}
	return count + own_draw_item_count();
}

void GubbinsBoard::hold_probes() {
	bool needs_sampler = false;
	bool needs_render_time = false;
	bool needs_census = false;
	for (const Row &row : rows_) {
		if (row.figure.has_value()) {
			needs_sampler = needs_sampler || row.figure->needs_sampler();
			needs_render_time = needs_render_time || row.figure->needs_render_time();
			needs_census = needs_census || row.figure->needs_census();
		}
	}
	if (probes_.is_null()) {
		probes_ = GubbinsProbes::get_shared();
	}
	hold_sampler(needs_sampler);
	hold_census(needs_census);
	hold_render_time(needs_render_time && get_viewport() != nullptr ? get_viewport()->get_viewport_rid() : godot::RID());
}

void GubbinsBoard::resize_to(const godot::Vector2 &size) {
	if (get_size() == size) {
		return;
	}
	resizing_self_ = true;
	set_size(size);
	resizing_self_ = false;
}

void GubbinsBoard::let_go_of_probes() {
	if (probes_.is_null()) {
		return;
	}
	hold_sampler(false);
	hold_census(false);
	hold_render_time(godot::RID());
}

void GubbinsBoard::hold_sampler(bool held) {
	if (held && sampler_.is_null()) {
		sampler_ = probes_->acquire_sampler();
	} else if (!held && sampler_.is_valid()) {
		sampler_.unref();
		probes_->release_sampler();
	}
}

void GubbinsBoard::hold_census(bool held) {
	if (held && census_.is_null()) {
		census_ = probes_->acquire_census();
	} else if (!held && census_.is_valid()) {
		census_.unref();
		probes_->release_census();
	}
}

void GubbinsBoard::hold_render_time(const godot::RID &viewport) {
	if (viewport == render_time_viewport_) {
		return;
	}
	if (render_time_viewport_.is_valid()) {
		probes_->release_render_time(render_time_viewport_);
	}
	render_time_viewport_ = viewport;
	if (render_time_viewport_.is_valid()) {
		probes_->acquire_render_time(render_time_viewport_);
	}
}

FigureContext GubbinsBoard::context() const {
	return FigureContext{ sampler_.ptr(), render_time_viewport_, bound_by_.has_value() ? &*bound_by_ : nullptr,
		census_.ptr() };
}

void GubbinsBoard::_process(double p_delta) {
	godot::Time *time = godot::Time::get_singleton();
	const int64_t start = static_cast<int64_t>(time->get_ticks_usec());
	if (sources_revision_ != figure_sources_revision()) {
		rebuild();
	}
	const auto frame_usec = static_cast<int64_t>(p_delta * 1'000'000.0);
	const FigureContext reading = context();
	for (RateGroup &group : groups_) {
		if (group.clock.due(start)) {
			for (const godot::Ref<GubbinsSource> &source : group.sources) {
				source->poll(start);
			}
			if (group.feeds_bound_by) {
				bound_by_->sample(start, reading, *host_.ptr());
			}
			const auto in_view = static_cast<std::size_t>(std::count_if(group.rows.begin(), group.rows.end(),
					[this](std::uint32_t index) { return rows_[index].in_view; }));
			group.spread.start(in_view, start, group.clock.interval());
		}
		refresh_next(group, group.spread.take(start, frame_usec), reading);
	}
	on_worked(start, frame_usec);
	if (relayout_) {
		relayout_ = false;
		lay_out();
	}
	flush_text();
	const int64_t end = static_cast<int64_t>(time->get_ticks_usec());
	last_self_usec_ = end - start;
	self_time_.add(end, last_self_usec_);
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
		refresh_value(row, context());
	}
}

const godot::Color &GubbinsBoard::band_colour(logic::Band band, PaletteRole fallback) const {
	switch (band) {
		case logic::Band::GOOD:
			return colours_[ROLE_GOOD];
		case logic::Band::WARNING:
			return colours_[ROLE_WARNING];
		case logic::Band::BAD:
			return colours_[ROLE_BAD];
		case logic::Band::NONE:
			break;
	}
	return colours_[fallback];
}

void GubbinsBoard::refresh_text(Row &row) {
	if (!bound_by_.has_value()) {
		return;
	}
	// Coloured by the judged window's mean frame against the frame's budget, as the verdict is about the frame.
	const godot::Color &shown = bound_by_->judged() ?
			band_colour(logic::band_of(bound_by_->frame_ms(), row.budget, warning_share_, true), ROLE_TEXT) :
			colours_[ROLE_TEXT_MUTED];
	if (row.value.show_text(bound_by_->text(), shown, style_)) {
		++text_writes_;
	}
	row.value.move_to(row.rect.position + godot::Vector2(std::max(0.0f, row.rect.size.x - row.value.width()), 0.0f));
	if (row.value.width() > widest_text_) {
		widest_text_ = row.value.width();
		// A text wider than the column has been: the board lays out again for it (rarely: the width only grows).
		if (widest_text_ > value_width_) {
			update_minimum_size();
			relayout_ = true;
		}
	}
}

void GubbinsBoard::refresh_value(Row &row, const FigureContext &reading) {
	const Figure &figure = *row.figure;
	if (figure.kind == FigureKind::TEXT) {
		refresh_text(row);
		return;
	}
	const double value = read_figure(figure, reading);
	const godot::Color &shown =
			band_colour(logic::band_of(value, row.budget, warning_share_, figure.higher_is_worse), ROLE_TEXT);
	if (row.value.show_value(value, figure.unit, figure.precision, shown, style_, row.rect.size.x)) {
		++text_writes_;
	}
}

void GubbinsBoard::refresh_graph(Row &row) {
	if (sampler_.is_null()) {
		return;
	}
	const Figure &figure = *row.figure;
	draw::GraphFrame frame;
	frame.stacked = figure.style == GraphStyle::STACKED;
	for (std::uint32_t part = 0; part < GubbinsSampler::PART_MAX && frame.series_count < frame.series.size(); ++part) {
		if ((figure.series & (1u << part)) != 0) {
			frame.series[frame.series_count++] = &sampler_->history(static_cast<GubbinsSampler::Part>(part));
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
	frame.top = row.scale.update(peak);
	std::array<float, logic::GraphScale::MAX_GRID_LINES> lines{};
	frame.grid_step = row.scale.grid_lines(lines.data(), lines.size()) > 0 ? lines[0] : 0.0f;
	frame.budget = static_cast<float>(row.budget);
	row.graph.draw(frame);
	if (row.value.show_value(frame.top, logic::ValueUnit::MILLISECONDS, 0, colours_[ROLE_TEXT_MUTED], style_,
				row.rect.size.x)) {
		++text_writes_;
	}
}

void GubbinsBoard::place_row(Row &row, bool in_view) {
	row.in_view = in_view;
	row.label.set_visible(in_view);
	row.value.set_visible(in_view);
	row.graph.set_visible(in_view);
	if (!in_view) {
		return;
	}
	row.label.move_to(row.rect.position);
	row.value.move_to(row.rect.position);
	if (row.kind() == FigureKind::GRAPH) {
		row.graph.move_to(row.rect.position + godot::Vector2(0.0f, line_height_));
		row.graph.set_size(godot::Vector2(row.rect.size.x, std::max(0.0f, row.rect.size.y - line_height_)));
	}
	refresh(row);
}

float GubbinsBoard::widest_label() const {
	float widest = 0.0f;
	for (const Row &row : rows_) {
		widest = std::max(widest, row.label.width());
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
	rebuild();
	update_minimum_size();
}

void GubbinsBoard::set_probes(const godot::Ref<GubbinsProbes> &probes) {
	ERR_FAIL_COND_MSG(active_, "GubbinsBoard: set the probes while the board is hidden.");
	probes_ = probes;
}

} // namespace gubbins
