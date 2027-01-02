#include "modules/remote/logic/watch_texts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "modules/remote/logic/budget_texts.h"
#include "modules/remote/logic/node_text.h"

namespace gubbins::remote {

namespace {

/// Around the begin of an event, a record shows each row, and further away one in four.
constexpr std::int64_t CLOSE_USEC = 3'000'000;
constexpr std::size_t FAR_ROWS = 4;

/// From this share of the time on, a watch says that its condition could not be judged.
constexpr double UNKNOWN_SHARE = 0.1;

std::string decimals(double value, int places) {
	std::array<char, 48> text{};
	std::snprintf(text.data(), text.size(), "%.*f", places, value);
	return text.data();
}

std::string seconds_text(std::int64_t usec) {
	return decimals(static_cast<double>(std::max<std::int64_t>(usec, 0)) / 1e6, 1) + " s";
}

std::string count_of(std::int64_t count, const char *one, const char *several) {
	return std::to_string(count) + " " + (count == 1 ? one : several);
}

const WatchTold *watch_of(const BoardTold &board, std::uint32_t id) {
	const auto found = std::find_if(board.watches.begin(), board.watches.end(), [id](const WatchTold &watch) { return watch.id == id; });
	return found == board.watches.end() ? nullptr : &*found;
}

const WatchEvent *event_of(const BoardTold &board, std::int64_t number) {
	const auto found = std::find_if(board.events.begin(), board.events.end(), [number](const WatchEvent &event) { return event.number == number; });
	return found == board.events.end() ? nullptr : &*found;
}

/// What came and when, without its number.
std::string told_event(const WatchEvent &event, const WatchTold &watch, std::int64_t now_usec) {
	std::string text = seconds_text(now_usec - event.began_usec) + " ago";
	if (event.text.empty()) {
		if (event.ended_usec != WatchEvent::STILL_OPEN) {
			text += (event.broken.has_value() ? ", over its budget for " : ", true for ") + seconds_text(event.ended_usec - event.began_usec) + (event.is_lost ? ", then no longer measured" : "");
		} else {
			text += std::string(", still ") + (event.broken.has_value() ? "over its budget" : "true") + (watch.end == WatchEnd::RUNS ? "" : " at the end of the watch");
		}
	} else if (event.count > 1) {
		text += ", " + std::to_string(event.count) + " times, the last " + seconds_text(now_usec - event.ended_usec) + " ago";
	}
	if (watch.on == WatchOn::FIGURE || !std::isnan(event.worst)) {
		text += ", worst " + worst_text(watch, event);
	}
	if (!event.text.empty()) {
		text += ": " + marked_string(event.text, event.is_cut);
	}
	return text;
}

std::string end_text(const WatchTold &watch) {
	switch (watch.end) {
		case WatchEnd::TIME_OVER:
			return watch.is_end_new ? "its time is over now (`run_s`)" : "its time is over";
		case WatchEnd::BY_AGENT:
			return "ended by you";
		case WatchEnd::REPLACED:
			return "replaced by a newer one";
		case WatchEnd::BY_PERSON:
			return "ended by the person at the game";
		case WatchEnd::HEADSET:
			return "ended, because the game runs in a headset now, where nobody sees the key";
		case WatchEnd::GAME_ENDED:
			return "ran until the end of the game";
		case WatchEnd::RUNS:
			break;
	}
	return "runs" + (watch.is_whole_run ? " until the end of the game, " : ", " + seconds_text(static_cast<std::int64_t>(watch.left_s * 1e6)) + " left, ") + decimals(watch.cost_us, 1) + " us a frame";
}

/// How a watch on `on` can have fewer events.
std::string advice_of(WatchOn on) {
	switch (on) {
		case WatchOn::PERSON:
			return {};
		case WatchOn::FIGURE:
			return "a longer `for`, or ";
		case WatchOn::BUDGET:
			return "fewer `names`, or ";
		default:
			return "`match` or a higher `severity`, or ";
	}
}

/// Why the condition had no answer, for most of the time that it had none.
std::string unknown_text(const WatchTold &watch) {
	const WatchUnknown &unknown = watch.unknown;
	if (unknown.missing_usec >= unknown.early_usec) {
		return watch.columns[unknown.column].name + " (" + not_judged_text(unknown.why) + ")";
	}
	return unknown.has_slope ? "the condition needs more time" : "the condition has no answer";
}

/// Its condition was never judged, so no event says nothing of the game.
bool is_unknown(const WatchTold &watch) {
	return watch.unknown.usec() > 0 && watch.unknown.usec() >= watch.unknown.looked_usec;
}

bool is_on_hold(const WatchTold &watch, std::int64_t now_usec) {
	return watch.end == WatchEnd::RUNS && watch.tally.hold_until_usec > now_usec;
}

/// What its limits kept back or it could not read, and what to do. `separator` comes before each.
std::string losses(const WatchTold &watch, std::int64_t now_usec, const std::string &separator) {
	const WatchTally &tally = watch.tally;
	std::string text;
	if (tally.held_back > 0) {
		text += separator + (is_on_hold(watch, now_usec) ? "On hold for " + seconds_text(tally.hold_until_usec - now_usec) + ": " : "Too quickly to keep each, ") +
				std::to_string(tally.held_back) + " more came" + (std::isnan(tally.held_worst) ? std::string() : ", worst " + worst_text(watch, tally.held_worst)) + ". Use " + advice_of(watch.on) + "a higher `events_a_minute`.";
	}
	if (tally.dropped > 0 || tally.records_dropped > 0) {
		text += separator + "The memory was full: " + count_of(tally.dropped, "event", "events") + " and " + count_of(tally.records_dropped, "record", "records") + " went, the oldest first.";
	}
	if (const WatchUnknown &unknown = watch.unknown; !is_unknown(watch) && static_cast<double>(unknown.usec()) > UNKNOWN_SHARE * static_cast<double>(unknown.looked_usec)) {
		text += separator + "Not measured for " + seconds_text(unknown.usec()) + " of " + seconds_text(unknown.looked_usec) + ": " + unknown_text(watch) + ".";
	}
	for (const WatchTold::Gone &gone : watch.gone) {
		const std::string time = seconds_text(static_cast<std::int64_t>(gone.seconds * 1e6));
		text += separator + gone.name + (watch.end == WatchEnd::RUNS ? " has no value now: its node is gone for " + time + ". The watch looks for it at the same path." : " had no value at the end of the watch: its node was gone for " + time + ".");
	}
	return text;
}

} // namespace

std::string number_text(double value, logic::ValueUnit unit, int precision) {
	if (std::isnan(value)) {
		return "not measured";
	}
	std::array<char, logic::MAX_FORMATTED> text{};
	const std::size_t size = logic::format(logic::quantise(value, unit, precision), unit, precision, text.data(), text.size());
	return std::string(text.data(), size);
}

std::string worst_text(const WatchTold &watch, double value) {
	if (watch.on != WatchOn::FIGURE) {
		return number_text(value, logic::ValueUnit::MILLISECONDS, 1);
	}
	const WatchColumn &column = watch.columns[watch.worst_column];
	return column.name + " " + number_text(value, column.unit, column.precision);
}

std::string worst_text(const WatchTold &watch, const WatchEvent &event) {
	if (!event.broken.has_value()) {
		return worst_text(watch, event.worst);
	}
	const WatchColumn &column = watch.columns[event.broken->column];
	return column.name + " " + number_text(event.worst, column.unit, column.precision) + " (budget " + number_text(event.broken->budget, column.unit, column.precision) + ")";
}

std::string watch_line(const WatchTold &watch, std::int64_t now_usec) {
	return watch.name + " (" + (watch.on == WatchOn::FIGURE ? watch.when : std::string(watch_on_name(watch.on)) + (watch.key.empty() ? "" : ", " + watch.key)) + "): " +
			(is_unknown(watch) ? "not measured: " + unknown_text(watch) : count_of(watch.tally.events, "event", "events")) + ", " + end_text(watch) +
			(is_on_hold(watch, now_usec) ? ", on hold" : "") + ".";
}

std::string run_text(const WatchTold &watch, std::int64_t now_usec) {
	std::string text = watch.budgets.has_value() ? run_budgets_text(*watch.budgets, watch.columns) : watch_line(watch, now_usec) + losses(watch, now_usec, " ");
	// The line of any other watch says it.
	if (watch.budgets.has_value() && watch.end != WatchEnd::RUNS && watch.end != WatchEnd::GAME_ENDED) {
		text += " The watch is over: " + end_text(watch) + ".";
	}
	return text;
}

std::string line_for_person(const WatchTold &watch, std::int64_t now_usec) {
	return watch.on == WatchOn::PERSON ? watch.name + ": waits for you to press " + watch.key + "." : watch_line(watch, now_usec);
}

logic::TextEntries board_text(const BoardTold &board) {
	logic::TextEntries text;
	for (const WatchTold &watch : board.watches) {
		text.add("\n" + watch_line(watch, board.now_usec) + losses(watch, board.now_usec, "\n  "));
		if (watch.budgets.has_value()) {
			text.add("\n  " + budgets_text(*watch.budgets, watch.columns));
		}
		struct Named {
			const char *name;
			std::int64_t number;
		};
		std::int64_t told = 0;
		for (const Named &named : { Named{ "first", watch.tally.first }, Named{ "worst", watch.tally.worst }, Named{ "last", watch.tally.last } }) {
			const WatchEvent *event = event_of(board, named.number);
			if (event == nullptr || (named.number == told && named.number != 0)) {
				continue;
			}
			told = named.number;
			text.add(std::string("\n  ") + (watch.tally.first == watch.tally.last ? "only" : named.name) + " #" + std::to_string(event->number) + ": " + told_event(*event, watch, board.now_usec));
		}
	}
	bool is_first = true;
	for (const std::int64_t number : board.fresh) {
		const WatchEvent *event = event_of(board, number);
		const WatchTold *watch = event == nullptr ? nullptr : watch_of(board, event->watch);
		if (watch == nullptr) {
			continue;
		}
		text.add(std::string(is_first ? "\nNew events:" : "") + "\n#" + std::to_string(number) + " " + watch->name + ": " + told_event(*event, *watch, board.now_usec));
		is_first = false;
	}
	if (board.more_fresh > 0) {
		text.add("\n" + std::to_string(board.more_fresh) + " older new events are not shown. The limit `answer_events` sets how many come.");
	}
	return text;
}

void add_rows(logic::TextEntries &text, const WatchRecord &record, const std::vector<WatchColumn> &columns, std::int64_t zero_usec, std::string_view zero) {
	const std::string from(zero);
	// A watch on the budgets can get more columns later, always after those that it has.
	const std::size_t width = record.times_usec.empty() ? columns.size() : record.values.size() / record.times_usec.size();
	std::string line = "\nFour rows a second around " + from + ", and one a second further away. Time from " + from + " in s";
	for (std::size_t column = 0; column < width; ++column) {
		line += " | " + columns[column].name;
	}
	text.add(line);
	for (std::size_t row = 0; row < record.times_usec.size(); ++row) {
		const std::int64_t since = record.times_usec[row] - zero_usec;
		if (std::llabs(since) > CLOSE_USEC && row % FAR_ROWS != 0) {
			continue;
		}
		line = "\n" + decimals(static_cast<double>(since) / 1e6, 2);
		for (std::size_t column = 0; column < width; ++column) {
			line += " | " + number_text(record.values[row * width + column], columns[column].unit, columns[column].precision);
		}
		text.add(line);
	}
}

std::string picture_text(const EventPicture &picture) {
	switch (picture.state) {
		case EventPicture::State::NOT_ALLOWED:
			return "It has no picture, because the user did not allow pictures. They must start this server with --allow-picture.";
		case EventPicture::State::COMES:
			return "Its picture is not ready yet. Ask again.";
		case EventPicture::State::HERE:
			return "It has a picture of the last frame that was drawn before the press. Get it with `number` and `picture`: true.";
		case EventPicture::State::FAILED:
			return "It has no picture. " + picture.problem;
		case EventPicture::State::GONE:
			return "Its picture is gone, because the room for pictures was full (`picture_kib`, and at most " + std::to_string(WatchEvents::MOST_PICTURES) + ").";
		case EventPicture::State::NONE:
			break;
	}
	return {};
}

logic::TextEntries event_text(const BoardTold &board, const WatchEvent &event) {
	logic::TextEntries text;
	const WatchTold *watch = watch_of(board, event.watch);
	if (watch == nullptr) {
		return text;
	}
	text.add("\n#" + std::to_string(event.number) + " " + watch->name + ": " + told_event(event, *watch, board.now_usec));
	if (const std::string picture = picture_text(event.picture); !picture.empty()) {
		text.add("\n" + picture);
	}
	if (const std::int64_t stopped_us = event.picture.stopped_us; stopped_us > 0) {
		text.add("\nThe renderer stopped the game for " + std::to_string((stopped_us + 999) / 1'000) + " ms to take a picture, just after the press.");
	}
	if (watch->columns.empty()) {
		text.add("\nIt has no record, because the watch has no `names`.");
		return text;
	}
	if (event.record == nullptr) {
		text.add(event.number <= watch->tally.last && board.now_usec - event.noted_usec < 6'000'000 ? "\nIts record comes 5 s after the watch noted it. Ask again then."
																				   : "\nIts record is gone, because the memory was full.");
		return text;
	}
	add_rows(text, *event.record, watch->columns, event.began_usec, "its begin");
	return text;
}

std::string limits_text(const WatchLimits &limits) {
	std::string text;
	for (std::size_t index = 0; index < WatchLimits::RANGES.size(); ++index) {
		const auto limit = static_cast<WatchLimit>(index);
		const WatchLimits::Range &range = WatchLimits::range(limit);
		text += "\n" + std::string(range.name) + " = " + std::to_string(limits[limit]) + ": " + std::string(range.what) + ". From " + std::to_string(range.lowest) + " to " +
				std::to_string(limits.highest(limit)) + (limits.is_of_project(limit) ? ", which the project set." : ".");
	}
	return text;
}

std::string figure_line(const FigureTold &figure) {
	const auto written = [&figure](double value) { return number_text(value, figure.column.unit, figure.column.precision); };
	const logic::ValueSummary &summary = figure.summary;
	std::string text = "\n" + figure.column.name + ": now " + written(figure.now);
	if (!summary.middle.has_value() || !summary.worst.has_value()) {
		return text + ".";
	}
	text += ", middle " + written(*summary.middle) + ", worst " + written(*summary.worst);
	if (summary.worst_share.has_value()) {
		text += ", worst 1 % from " + written(*summary.worst_share);
	}
	return text + " (" + std::to_string(summary.samples) + (figure.is_every_frame ? " frames in " : " values in ") + decimals(figure.seconds, 1) + " s).";
}

} // namespace gubbins::remote
