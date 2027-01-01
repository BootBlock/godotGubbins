#include "modules/redline/frame_summary.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/draw/text_cut.h"
#include "core/gubbins_host.h"

namespace gubbins {

namespace {

// Its spacing, in the board's units before its scale.
/// The space between the large figure and its unit, and the least between that and the state.
constexpr float UNIT_GAP = 5.0f;
constexpr float STATE_GAP = 16.0f;
/// The space round the bar, its thickness, and the gap between two parts of it.
constexpr float BAR_ABOVE = 8.0f;
constexpr float BAR_HEIGHT = 10.0f;
constexpr float BAR_BELOW = 10.0f;
constexpr float PART_GAP = 2.0f;
/// The mark of the budget on a bar that the work overruns: its width, and how far it passes the bar at each end.
constexpr float MARK_WIDTH = 2.0f;
constexpr float MARK_REACH = 3.0f;
constexpr float SWATCH = 7.0f;
constexpr float SWATCH_GAP = 4.0f;
constexpr float BADGE_BELOW = 4.0f;
/// The least space between two entries of the legend, and the space under it.
constexpr float COLUMN_GAP = 8.0f;
/// The widest usual time of a part and of a budget. A longer time shows fewer places (`short_precision`).
constexpr std::string_view WIDEST_PART = "8.88 ms";
constexpr std::string_view WIDEST_BUDGET = "88.88 ms";
constexpr float BELOW = 16.0f;
/// How strong the track of the bar is, as the alpha of the text's colour.
constexpr float TRACK_ALPHA = 0.1f;
constexpr float BUDGET_SWATCH_ALPHA = 0.4f;
/// How strong a part is that holds a wait.
constexpr float WAIT_ALPHA = 0.4f;

/// The parts that are scripts, by their place in the summary.
constexpr std::size_t PHYSICS = 0;
constexpr std::size_t PROCESS = 1;
constexpr std::size_t DRAW = 2;

/// From here on a time has three digits before its point.
constexpr double WIDE_TIME_MS = 99.995;

constexpr double NOT_READ = std::numeric_limits<double>::quiet_NaN();

/// What each state means, by `logic::FrameState`. Empty where its words say it all.
constexpr std::array<const char *, logic::FRAME_STATES> DETAILS{ "", "", "The game has time to spare.",
	"Each frame is on time.", "The work almost fills the frame.", "Some frames take much longer.",
	"The mean frame takes too long." };

float ascent_of(const draw::TextStyle &style) {
	return style.font.is_valid() ? static_cast<float>(style.font->get_ascent(style.size)) : 0.0f;
}

float snapped(float value) {
	return std::floor(value);
}

/// The places that a time of the legend shows, at most `precision`: fewer from 100 ms, so it stays in its column.
std::int32_t short_precision(double value, std::int32_t precision) {
	constexpr double LONG_MS = 100.0;
	constexpr double VERY_LONG_MS = 1000.0;
	if (!(value >= LONG_MS)) {
		return precision;
	}
	return value >= VERY_LONG_MS ? 0 : std::min(precision, 1);
}

/// Where the lines of it start, from its top.
struct Lines {
	float time;
	float bar;
	float names;
	float values;
	float end;
};

Lines lines_of(const FrameSummary::Wear &wear) {
	Lines lines{};
	lines.time = std::ceil(wear.caption.line_height());
	lines.bar = lines.time + std::ceil(wear.display.line_height()) + snapped(BAR_ABOVE * wear.scale);
	lines.names = lines.bar + std::round((BAR_HEIGHT + BAR_BELOW) * wear.scale);
	lines.values = lines.names + std::ceil(wear.caption.line_height());
	lines.end = lines.values + std::ceil(wear.figure.line_height()) + snapped(BELOW * wear.scale);
	return lines;
}

/// Shows `value` with its left edge at `at`, whatever its width.
bool show_left(draw::TextCell &cell, double value, const Figure &figure, const godot::Color &colour, const godot::Color &unit,
		const draw::TextStyle &style, const godot::Vector2 &at) {
	const bool wrote = cell.show_value(value, figure.unit, short_precision(value, figure.precision), colour, unit, style, 0.0f);
	cell.move_to(at + godot::Vector2(cell.width(), 0.0f));
	return wrote;
}

} // namespace

FrameSummary::Judged FrameSummary::judged(const char *id, FigureHold &hold, const GubbinsHost &host) const {
	Judged judged;
	// Each id is one of the catalogue's own, so it always names a figure.
	judged.figure = resolve_figure(id, host).value_or(Figure());
	judged.budget = judged.figure.budget.is_empty() ? NOT_READ : host.budget(judged.figure.budget, host.tier_name());
	hold.need(judged.figure, host);
	return judged;
}

void FrameSummary::create(draw::GlyphBatch &text, BarLayer &bars, const godot::RID &parent, FigureHold &hold,
		const GubbinsHost &host) {
	mean_ = judged("frame.mean", hold, host);
	slowest_ = judged("frame.low_1", hold, host);
	work_ = judged("work.mean", hold, host);
	rate_ = judged("fps", hold, host);
	constexpr std::array<const char *, PARTS> PART_IDS{ "physics.mean", "process.mean", "draw.mean" };
	constexpr std::array<const char *, PARTS + 1> NAMES{ "Physics", "Process", "Draw", "Budget" };
	bars_ = &bars;
	track_ = bars.add();
	for (std::size_t part = 0; part < PARTS; ++part) {
		parts_[part] = judged(PART_IDS[part], hold, host);
		part_ms_[part] = NOT_READ;
		fills_[part] = bars.add();
	}
	budget_mark_ = bars.add();
	for (std::size_t index = 0; index < legend_.size(); ++index) {
		Entry &entry = legend_[index];
		entry.name = host.translate(NAMES[index]);
		entry.label.create(text);
		entry.value.create(text);
		entry.swatch = bars.add();
	}
	for (std::size_t state = 0; state < states_.size(); ++state) {
		states_[state] = host.translate(logic::words_of(static_cast<logic::FrameState>(state)));
		details_[state] = DETAILS[state][0] == '\0' ? godot::String() : host.translate(DETAILS[state]);
	}
	caption_text_ = host.translate("Frame time");
	for (draw::TextCell *cell : { &caption_, &rate_value_, &time_, &time_unit_, &state_, &state_detail_ }) {
		cell->create(text);
	}
	badge_.create(parent);
	// Under the text, whose items have the default index.
	godot::RenderingServer::get_singleton()->canvas_item_set_draw_index(badge_.rid(), -1);
}

float FrameSummary::height(const Wear &wear) {
	return lines_of(wear).end;
}

std::int64_t FrameSummary::place(const godot::Rect2 &area, bool in_view, const Wear &wear) {
	area_ = area;
	in_view_ = in_view;
	for (draw::TextCell *cell : { &caption_, &rate_value_, &time_, &time_unit_, &state_, &state_detail_ }) {
		cell->set_visible(in_view);
	}
	for (Entry &entry : legend_) {
		entry.label.set_visible(in_view);
		entry.value.set_visible(in_view);
	}
	badge_.set_visible(in_view);
	if (!in_view) {
		hide_bars();
		return 0;
	}
	const Lines lines = lines_of(wear);
	const godot::Color &muted = wear.colours[ROLE_TEXT_MUTED];
	std::int64_t written = caption_.show_text(caption_text_, muted, wear.caption) ? 1 : 0;
	caption_.move_to(area_.position);
	written += time_unit_.show_text("ms", muted, wear.unit) ? 1 : 0;
	written += place_legend(wear);
	const godot::Vector2 budget_at = area_.position + godot::Vector2(legend_[PARTS].x, lines.values);
	written += show_left(legend_[PARTS].value, mean_.budget, mean_.figure, wear.colours[ROLE_TEXT], muted, wear.figure, budget_at) ? 1 : 0;
	return written + show_state(wear);
}

void FrameSummary::hide_bars() {
	const auto hide = [this](std::size_t bar) { bars_->set(bar, godot::Rect2(), godot::Color()); };
	hide(track_);
	hide(budget_mark_);
	for (const std::size_t fill : fills_) {
		hide(fill);
	}
	for (const Entry &entry : legend_) {
		hide(entry.swatch);
	}
}

std::int64_t FrameSummary::place_legend(const Wear &wear) {
	const Lines lines = lines_of(wear);
	const float swatch = std::round(SWATCH * wear.scale);
	const float indent = swatch + std::round(SWATCH_GAP * wear.scale);
	// Each entry as wide as its name or its widest usual value, and the room that is left spread between them. Where that
	// leaves too little between two, the values keep their width and the names share what is left, so a long name is cut
	// and no value passes the end of the summary.
	const float part = std::ceil(wear.figure.value_width(WIDEST_PART));
	const float budget = std::ceil(wear.figure.value_width(WIDEST_BUDGET));
	std::array<float, PARTS + 1> widths{};
	float wanted = 0.0f;
	for (std::size_t index = 0; index < legend_.size(); ++index) {
		widths[index] = std::ceil(std::max(index < PARTS ? part : budget, indent + draw::text_width(legend_[index].name, wear.caption)));
		wanted += widths[index];
	}
	const auto gaps = static_cast<float>(legend_.size() - 1);
	const float least = COLUMN_GAP * wear.scale;
	float gap = (area_.size.x - wanted) / gaps;
	if (gap < least) {
		const float values = part * static_cast<float>(PARTS) + budget;
		const float names = wanted - values;
		const float spare = std::max(0.0f, area_.size.x - values - least * gaps);
		const float share = names > 0.0f ? std::min(1.0f, spare / names) : 0.0f;
		for (std::size_t index = 0; index < legend_.size(); ++index) {
			const float value = index < PARTS ? part : budget;
			widths[index] = value + std::floor((widths[index] - value) * share);
		}
		gap = std::max(0.0f, std::min(least, (area_.size.x - values) / gaps));
	}
	std::int64_t written = 0;
	float x = 0.0f;
	for (std::size_t index = 0; index < legend_.size(); ++index) {
		Entry &entry = legend_[index];
		entry.x = snapped(x);
		x += widths[index] + gap;
		const godot::Vector2 at = area_.position + godot::Vector2(entry.x, lines.names);
		entry.shown_name = draw::cut_to_width(entry.name, wear.caption, widths[index] - indent, draw::Cut::END);
		written += entry.label.show_text(entry.shown_name, wear.colours[ROLE_TEXT_MUTED], wear.caption) ? 1 : 0;
		entry.label.move_to(at + godot::Vector2(indent, 0.0f));
		const float down = std::round((wear.caption.line_height() - swatch) * 0.5f);
		// The budget is the track, so its swatch is the track's.
		godot::Color colour = wear.colours[index < PARTS ? static_cast<std::size_t>(ROLE_GRAPH_LINE) + index : static_cast<std::size_t>(ROLE_BUDGET_LINE)];
		colour.a *= index < PARTS ? 1.0f : BUDGET_SWATCH_ALPHA;
		bars_->set(entry.swatch, godot::Rect2(at + godot::Vector2(0.0f, down), godot::Vector2(swatch, swatch)), colour);
	}
	return written;
}

std::int64_t FrameSummary::refresh(const FigureContext &reading, const Judge &judge, const Wear &wear) {
	if (!in_view_) {
		return 0;
	}
	const godot::Color &text = wear.colours[ROLE_TEXT];
	const godot::Color &muted = wear.colours[ROLE_TEXT_MUTED];
	const double mean = read_figure(mean_.figure, reading);
	std::int64_t written = time_.show_value(mean, logic::ValueUnit::NONE, mean_.figure.precision, text, muted, wear.display, 0.0f) ? 1 : 0;
	written += rate_value_.show_value(read_figure(rate_.figure, reading), rate_.figure.unit, rate_.figure.precision, text, muted,
					   wear.figure, area_.size.x) ?
			1 :
			0;
	rate_value_.move_to(area_.position);
	const Lines lines = lines_of(wear);
	for (std::size_t part = 0; part < PARTS; ++part) {
		part_ms_[part] = read_figure(parts_[part].figure, reading);
		const godot::Vector2 at = area_.position + godot::Vector2(legend_[part].x, lines.values);
		written += show_left(legend_[part].value, part_ms_[part], parts_[part].figure, text, muted, wear.figure, at) ? 1 : 0;
	}
	const logic::FrameTimes times{
		.mean_ms = mean,
		.slowest_ms = read_figure(slowest_.figure, reading),
		.work_ms = read_figure(work_.figure, reading),
		.scripts_ms = part_ms_[PHYSICS] + part_ms_[PROCESS],
	};
	const logic::FrameState state = logic::frame_state(times, judge.pace, mean_.budget, judge.warning_share);
	place_time(wear);
	place_bar(wear, judge.pace);
	const bool wide = mean >= WIDE_TIME_MS;
	if (state != state_shown_ || wide != is_time_wide_) {
		state_shown_ = state;
		is_time_wide_ = wide;
		written += show_state(wear);
	}
	return written;
}

void FrameSummary::place_time(const Wear &wear) {
	const Lines lines = lines_of(wear);
	time_.move_to(area_.position + godot::Vector2(time_.width(), lines.time));
	time_unit_.move_to(area_.position + godot::Vector2(time_.width() + UNIT_GAP * wear.scale,
												 lines.time + std::round(ascent_of(wear.display) - ascent_of(wear.unit))));
}

void FrameSummary::place_bar(const Wear &wear, const logic::Pace &pace) {
	double work = 0.0;
	for (const double part : part_ms_) {
		work += std::isfinite(part) ? part : 0.0;
	}
	has_wait_ = pace.may_hide_wait(work);
	const double whole = std::max(std::isfinite(mean_.budget) ? mean_.budget : 0.0, work);
	const float height = std::round(BAR_HEIGHT * wear.scale);
	const godot::Vector2 at = area_.position + godot::Vector2(0.0f, lines_of(wear).bar);
	const float per_ms = whole > 0.0 ? area_.size.x / static_cast<float>(whole) : 0.0f;
	godot::Color track = wear.colours[ROLE_TEXT];
	track.a *= TRACK_ALPHA;
	bars_->set(track_, godot::Rect2(at, godot::Vector2(area_.size.x, height)), track);
	const float gap = std::round(PART_GAP * wear.scale);
	float from = 0.0f;
	for (std::size_t part = 0; part < PARTS; ++part) {
		const float to = from + (std::isfinite(part_ms_[part]) ? static_cast<float>(part_ms_[part]) * per_ms : 0.0f);
		const float start = part > 0 ? from + gap : from;
		// A draw that holds the wait for the screen is no work for certain, so its part is faint.
		godot::Color fill = wear.colours[static_cast<std::size_t>(ROLE_GRAPH_LINE) + part];
		fill.a *= part == DRAW && has_wait_ ? WAIT_ALPHA : 1.0f;
		bars_->set(fills_[part], godot::Rect2(at + godot::Vector2(start, 0.0f), godot::Vector2(std::max(0.0f, to - start), height)), fill);
		from = to;
	}
	// Only a bar that the work overruns has its budget inside it; the end of every other bar is the budget.
	const bool overrun = !has_wait_ && std::isfinite(mean_.budget) && work > mean_.budget;
	const float reach = overrun ? std::round(MARK_REACH * wear.scale) : 0.0f;
	const float mark = overrun ? std::round(MARK_WIDTH * wear.scale) : 0.0f;
	bars_->set(budget_mark_, godot::Rect2(at + godot::Vector2(static_cast<float>(mean_.budget > 0.0 ? mean_.budget : 0.0) * per_ms - mark, -reach),
								   godot::Vector2(mark, height + reach * 2.0f)),
			wear.colours[ROLE_TEXT]);
}

std::int64_t FrameSummary::show_state(const Wear &wear) {
	const auto state = static_cast<std::size_t>(state_shown_);
	const Badge &badge = wear.badges[state];
	const Lines lines = lines_of(wear);
	godot::Vector2 inset;
	godot::Vector2 edges;
	if (badge.box.is_valid()) {
		inset = badge.box->get_offset() * wear.scale;
		edges = badge.box->get_minimum_size() * wear.scale;
	}
	// The room for the widest time of as many digits, so a new figure seldom moves the state.
	const float taken = wear.display.value_width(is_time_wide_ ? "888.88" : "88.88") + UNIT_GAP * wear.scale + wear.unit.value_width("ms") + STATE_GAP * wear.scale;
	const float room = std::max(0.0f, area_.size.x - taken);
	const godot::String words = draw::cut_to_width(states_[state], wear.badge, room - edges.x, draw::Cut::END);
	std::int64_t written = state_.show_text(words, badge.text, wear.badge) ? 1 : 0;
	const godot::Vector2 size = (godot::Vector2(state_.width(), wear.badge.line_height()) + edges).ceil();
	const float detail_line = wear.caption.line_height();
	const float below = BADGE_BELOW * wear.scale;
	const bool told = !details_[state].is_empty() && draw::cut_to_width(details_[state], wear.caption, room, draw::Cut::END) == details_[state];
	is_state_cut_ = words != states_[state] || (!told && !details_[state].is_empty());
	const float block = size.y + (told ? below + detail_line : 0.0f);
	const float top = lines.time + std::round(std::max(0.0f, wear.display.line_height() - block) * 0.5f);
	const godot::Vector2 at = area_.position + godot::Vector2(snapped(area_.size.x - size.x), top);
	godot::RenderingServer::get_singleton()->canvas_item_clear(badge_.rid());
	if (badge.box.is_valid()) {
		badge.box->draw(badge_.rid(), godot::Rect2(at, size));
	}
	state_.move_to(at + inset);
	written += state_detail_.show_text(told ? details_[state] : godot::String(), wear.colours[ROLE_TEXT_MUTED], wear.caption) ? 1 : 0;
	state_detail_.move_to(area_.position + godot::Vector2(snapped(area_.size.x - state_detail_.width()), top + size.y + below));
	return written;
}

godot::String FrameSummary::state_text() const {
	const auto state = static_cast<std::size_t>(state_shown_);
	return details_[state].is_empty() ? states_[state] : states_[state] + godot::String(". ") + details_[state];
}

godot::String FrameSummary::cut_texts() const {
	godot::PackedStringArray texts;
	if (is_state_cut_) {
		texts.push_back(state_text());
	}
	for (const Entry &entry : legend_) {
		if (entry.shown_name != entry.name) {
			texts.push_back(entry.name);
		}
	}
	return godot::String("\n").join(texts);
}

std::int64_t FrameSummary::item_count() const {
	std::int64_t count = badge_.exists() ? 1 : 0;
	for (const draw::TextCell *cell : { &caption_, &rate_value_, &time_, &time_unit_, &state_, &state_detail_ }) {
		count += cell->owns_item() ? 1 : 0;
	}
	for (const Entry &entry : legend_) {
		count += (entry.label.owns_item() ? 1 : 0) + (entry.value.owns_item() ? 1 : 0);
	}
	return count;
}

} // namespace gubbins
