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
	ClassDB::bind_method(D_METHOD("get_graph_scrolls"), &GubbinsBoard::get_graph_scrolls);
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
			// A theme it gives itself while it reads a changed host is built once, by the reader. A theme the game set
			// and then cleared gives way to the host's again.
			if (!theming_self_) {
				if (active_) {
					theming_self_ = true;
					theme_.apply(*this, *GubbinsHost::get_installed().ptr());
					theming_self_ = false;
				}
				rebuild();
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
	}
	hold_hitches(active_);
	listen_to_changed(host_, callable_mp(this, &GubbinsBoard::on_host_changed), active_);
	listen_to_changed(get_pins(), callable_mp(this, &GubbinsBoard::relay_pins_changed), active_);
	on_active_changed(active_);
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
	theming_self_ = true;
	theme_.apply(*this, *GubbinsHost::get_installed().ptr());
	theming_self_ = false;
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
	draw::GraphColours graph_colours;
	graph_colours.series = { colours_[ROLE_GRAPH_LINE], colours_[ROLE_GRAPH_LINE_2], colours_[ROLE_GRAPH_LINE_3] };
	graph_colours.fill = colours_[ROLE_GRAPH_FILL];
	graph_colours.budget = colours_[ROLE_BUDGET_LINE];
	graph_colours.grid = colours_[ROLE_GRAPH_GRID];
	graph_colours.background = godot::Color(0.0f, 0.0f, 0.0f, 0.0f);
	graph_colours.marker = colours_[ROLE_BAD];
	graphs_.set_colours(graph_colours);
	warning_share_ = host_->warning_share();

	style_.set(get_theme_font("font"),
			std::max(1, static_cast<int32_t>(
								std::lround(static_cast<float>(get_theme_font_size("font_size")) * ui_scale_))));
	const godot::StringName type = get_class();
	frame_ = has_theme_stylebox("panel", type) ? get_theme_stylebox("panel", type) : godot::Ref<godot::StyleBox>();
	padding_ = frame_.is_valid() ? frame_->get_content_margin(godot::SIDE_LEFT) : default_padding();
	line_height_ = style_.font.is_valid() ? static_cast<float>(style_.font->get_height(style_.size)) : 0.0f;
	// Measured the way the values are drawn, so the column fits them exactly.
	value_width_ = style_.value_width(WIDEST_VALUE);
}

void GubbinsBoard::build() {
	rows_.clear();
	groups_.clear();
	hold_.begin();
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
			if (row.figure->kind == FigureKind::HEADING) {
				label_colour = colours_[ROLE_ACCENT];
			} else {
				row.value.create(rows_text_);
				if (!row.figure->budget.is_empty()) {
					row.budget = host_->budget(row.figure->budget, tier);
				}
				row.feed = hold_.need(*row.figure, *host_.ptr());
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
	catalogue_revision_ = figure_catalogue_revision();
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
	if (catalogue_revision_ != figure_catalogue_revision()) {
		rebuild();
	}
	const auto frame_usec = static_cast<int64_t>(p_delta * 1'000'000.0);
	const FigureContext reading = hold_.context();
	for (RateGroup &group : groups_) {
		if (group.clock.due(start)) {
			for (const godot::Ref<GubbinsSource> &source : group.sources) {
				source->poll(start);
			}
			for (FigureFeed *feed : group.feeds) {
				feed->sample(start, reading, *host_.ptr());
			}
			const auto in_view = static_cast<std::size_t>(std::count_if(group.rows.begin(), group.rows.end(),
					[this](std::uint32_t index) { return rows_[index].in_view; }));
			group.spread.start(in_view, start, group.clock.interval());
		}
		refresh_next(group, group.spread.take(start, frame_usec), reading);
	}
	scroll_graphs();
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
		refresh_value(row, hold_.context());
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
	if (row.feed == nullptr) {
		return;
	}
	// Coloured by the value the feed bands its text by against the row's budget ("Bound by": the judged window's mean
	// frame against the frame's budget), muted while it has none.
	const double banded = row.feed->text_band_value(*row.figure);
	const godot::Color &shown = banded == banded ?
			band_colour(logic::band_of(banded, row.budget, warning_share_, true), ROLE_TEXT) :
			colours_[ROLE_TEXT_MUTED];
	if (row.value.show_text(row.feed->text(*row.figure), shown, style_)) {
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
	frame.top = row.scale.update(peak);
	std::array<float, logic::GraphScale::MAX_GRID_LINES> lines{};
	frame.grid_step = row.scale.grid_lines(lines.data(), lines.size()) > 0 ? lines[0] : 0.0f;
	frame.budget = static_cast<float>(row.budget);
	mark_hitches(row, *sampler, frame.series_count > 0 ? frame.series[0]->count() : 0);
	frame.marks = mark_ago_;
	frame.newest = sampler->totals().frames;
	row.graph.draw(frame);
	if (row.value.show_value(frame.top, logic::ValueUnit::MILLISECONDS, 0, colours_[ROLE_TEXT_MUTED], style_,
				row.rect.size.x)) {
		++text_writes_;
	}
}

void GubbinsBoard::mark_hitches(Row &row, const GubbinsSampler &sampler, std::size_t held) {
	mark_ago_.clear();
	row.marks.clear();
	row.marks_newest = sampler.totals().frames;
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
	const std::int64_t newest = sampler->totals().frames;
	for (const std::uint32_t index : graph_rows_) {
		Row &row = rows_[index];
		if (row.in_view) {
			row.graph.scroll_to(newest);
		}
	}
}

std::int64_t GubbinsBoard::mark_at(const Row &row, const godot::Vector2 &position) const {
	constexpr float REACH_PX = 3.0f;
	constexpr auto SAMPLES = static_cast<float>(draw::GraphMaterial::SAMPLES);
	const float width = row.rect.size.x;
	const float local_x = position.x - row.rect.position.x;
	if (row.marks.empty() || width <= 0.0f || local_x < 0.0f || local_x >= width ||
			position.y < row.rect.position.y + line_height_ || position.y >= row.rect.get_end().y) {
		return -1;
	}
	// The sample under the point, as the shader lays them out: `lag` held back, scrolled `scroll` into them.
	const auto shown = std::max(1.0f, SAMPLES - static_cast<float>(row.graph.lag()));
	const float ago = SAMPLES - 1.0f - (std::floor(local_x / width * shown) + static_cast<float>(row.graph.scroll()));
	const float reach = std::max(1.0f, std::ceil(scaled(REACH_PX) * shown / width));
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
	hold_.set_probes(probes);
}

} // namespace gubbins
