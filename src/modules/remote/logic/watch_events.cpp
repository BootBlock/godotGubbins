#include "modules/remote/logic/watch_events.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "modules/remote/logic/watch_limits.h"

namespace gubbins::remote {

namespace {

bool is_worse(bool higher_is_worse, double value, double than) {
	if (std::isnan(value) || std::isnan(than)) {
		return !std::isnan(value);
	}
	return higher_is_worse ? value > than : value < than;
}

} // namespace

std::size_t WatchRecord::bytes() const {
	return sizeof(WatchRecord) + values.capacity() * sizeof(float) + times_usec.capacity() * sizeof(std::int64_t);
}

std::size_t WatchEvent::bytes() const {
	return sizeof(WatchEvent) + text.capacity() + (record != nullptr ? record->bytes() : 0);
}

void WatchEvents::set_limits(const Limits &limits) {
	limits_ = limits;
	make_room();
	make_room_for_pictures();
}

void WatchEvents::add_watch(std::uint32_t watch, bool higher_is_worse) {
	tallies_[watch].higher_is_worse = higher_is_worse;
}

void WatchEvents::forget_watch(std::uint32_t watch) {
	std::erase_if(events_, [&](const WatchEvent &event) {
		if (event.watch != watch) {
			return false;
		}
		bytes_ -= event.bytes();
		return true;
	});
	tallies_.erase(watch);
}

void WatchEvents::note_worst(Watched &watched, const WatchEvent &event) {
	if (event.broken.has_value()) {
		return;
	}
	const WatchEvent *worst = find(watched.tally.worst);
	if (worst == nullptr || is_worse(watched.higher_is_worse, event.worst, worst->worst)) {
		watched.tally.worst = event.number;
	}
}

std::int64_t WatchEvents::begin(std::uint32_t watch, std::int64_t now_usec, double worst, std::string text, bool is_cut, std::int64_t count, const std::optional<BrokenBudget> &broken) {
	Watched &watched = tallies_.at(watch);
	WatchTally &tally = watched.tally;
	tally.events += count;
	if (!text.empty()) {
		// Equal ones mostly come close together.
		const auto equal = std::find_if(events_.rbegin(), events_.rend(), [&](const WatchEvent &event) {
			return event.watch == watch && event.is_cut == is_cut && event.text == text;
		});
		if (equal != events_.rend()) {
			count_again(watched, *equal, now_usec, count, worst);
			return 0;
		}
	}
	if (now_usec - watched.minute_began_usec >= MINUTE_USEC || watched.in_minute == 0) {
		watched.minute_began_usec = now_usec;
		watched.in_minute = 0;
		tally.hold_until_usec = 0;
	}
	if (watched.in_minute >= limits_.most_a_minute) {
		tally.held_back += count;
		if (!broken.has_value()) {
			note_held(watched, worst);
		}
		tally.hold_until_usec = watched.minute_began_usec + MINUTE_USEC;
		return 0;
	}
	++watched.in_minute;
	WatchEvent event;
	event.number = ++last_number_;
	event.watch = watch;
	event.noted_usec = now_usec;
	event.began_usec = broken.has_value() ? broken->began_usec : now_usec;
	event.ended_usec = text.empty() ? WatchEvent::STILL_OPEN : now_usec;
	event.count = count;
	event.change = ++last_change_;
	tally.changed = last_change_;
	event.worst = worst;
	event.text = std::move(text);
	event.is_cut = is_cut;
	event.broken = broken;
	bytes_ += event.bytes();
	events_.push_back(std::move(event));
	tally.first = tally.first == 0 ? last_number_ : tally.first;
	tally.last = last_number_;
	note_worst(watched, events_.back());
	make_room();
	return last_number_;
}

void WatchEvents::note_held(Watched &watched, double value) {
	if (is_worse(watched.higher_is_worse, value, watched.tally.held_worst)) {
		watched.tally.held_worst = value;
	}
}

std::int64_t WatchEvents::begin_held(std::uint32_t watch, std::int64_t now_usec, std::int64_t began_usec, double value, const std::optional<BrokenBudget> &broken) {
	Watched &watched = tallies_.at(watch);
	if (now_usec < watched.tally.hold_until_usec) {
		if (!broken.has_value()) {
			note_held(watched, value);
		}
		return 0;
	}
	// It was counted as one that was held back.
	--watched.tally.events;
	--watched.tally.held_back;
	const std::int64_t number = begin(watch, now_usec, value, {}, false, 1, broken);
	if (WatchEvent *event = known(number)) {
		event->began_usec = broken.has_value() ? broken->began_usec : began_usec;
	}
	return number;
}

const WatchEvent *WatchEvents::find(std::int64_t number) const {
	const auto found = std::lower_bound(events_.begin(), events_.end(), number, [](const WatchEvent &event, std::int64_t asked) { return event.number < asked; });
	return found != events_.end() && found->number == number ? &*found : nullptr;
}

WatchEvent *WatchEvents::known(std::int64_t number) {
	return const_cast<WatchEvent *>(std::as_const(*this).find(number));
}

void WatchEvents::count_again(Watched &watched, WatchEvent &event, std::int64_t now_usec, std::int64_t count, double worst) {
	event.count += count;
	event.ended_usec = now_usec;
	event.worst = is_worse(watched.higher_is_worse, worst, event.worst) ? worst : event.worst;
	event.change = ++last_change_;
	watched.tally.changed = last_change_;
	note_worst(watched, event);
}

bool WatchEvents::repeat(std::int64_t number, std::int64_t now_usec) {
	WatchEvent *event = known(number);
	if (event == nullptr) {
		return false;
	}
	Watched &watched = tallies_.at(event->watch);
	++watched.tally.events;
	count_again(watched, *event, now_usec, 1, event->worst);
	return true;
}

void WatchEvents::hold_back(std::uint32_t watch, std::int64_t count) {
	WatchTally &tally = tallies_.at(watch).tally;
	tally.events += count;
	tally.held_back += count;
}

void WatchEvents::go_on(std::int64_t number, double value) {
	WatchEvent *event = known(number);
	if (event == nullptr) {
		return;
	}
	Watched &watched = tallies_.at(event->watch);
	if (is_worse(event->broken.has_value() ? event->broken->higher_is_worse : watched.higher_is_worse, value, event->worst)) {
		event->worst = value;
		note_worst(watched, *event);
	}
}

void WatchEvents::end(std::int64_t number, std::int64_t now_usec) {
	if (WatchEvent *event = known(number)) {
		event->ended_usec = now_usec;
	}
}

void WatchEvents::lose(std::int64_t number, std::int64_t now_usec) {
	if (WatchEvent *event = known(number)) {
		event->ended_usec = now_usec;
		event->is_lost = true;
	}
}

void WatchEvents::add_record(std::int64_t number, std::shared_ptr<const WatchRecord> record) {
	WatchEvent *event = known(number);
	if (event == nullptr) {
		return;
	}
	bytes_ -= event->bytes();
	event->record = std::move(record);
	bytes_ += event->bytes();
	make_room();
}

void WatchEvents::set_picture(std::int64_t number, EventPicture picture) {
	if (WatchEvent *event = known(number)) {
		picture.stopped_us = std::max(picture.stopped_us, event->picture.stopped_us);
		event->picture = std::move(picture);
		make_room_for_pictures();
	}
}

void WatchEvents::make_room_for_pictures() {
	// The events of one press have the same file.
	std::array<const PictureFile *, MOST_PICTURES> kept{};
	std::size_t count = 0;
	std::size_t bytes = 0;
	for (auto event = events_.rbegin(); event != events_.rend(); ++event) {
		if (event->picture.file == nullptr || std::ranges::find(kept, event->picture.file.get()) != kept.end()) {
			continue;
		}
		const std::size_t size = event->picture.file->bytes.size();
		if (count == MOST_PICTURES || bytes + size > limits_.most_picture_bytes) {
			event->picture = { EventPicture::State::GONE, nullptr, {}, event->picture.stopped_us };
			continue;
		}
		kept[count++] = event->picture.file.get();
		bytes += size;
	}
}

bool WatchEvents::always_stays(const WatchEvent &event) const {
	const WatchTally &tally = tallies_.at(event.watch).tally;
	return event.number == tally.first || event.number == tally.worst || event.number == tally.last;
}

void WatchEvents::make_room() {
	// The record of the worst one goes last of all, and the line of the first, the worst and the last one never goes.
	const auto drop_records = [this](const auto &may_go) {
		for (WatchEvent &event : events_) {
			if (bytes_ <= limits_.most_bytes) {
				return;
			}
			if (event.record != nullptr && may_go(event)) {
				bytes_ -= event.record->bytes();
				event.record.reset();
				++tallies_.at(event.watch).tally.records_dropped;
			}
		}
	};
	drop_records([this](const WatchEvent &event) { return !always_stays(event); });
	for (auto event = events_.begin(); event != events_.end() && bytes_ > limits_.most_bytes;) {
		if (always_stays(*event)) {
			++event;
			continue;
		}
		bytes_ -= event->bytes();
		++tallies_.at(event->watch).tally.dropped;
		event = events_.erase(event);
	}
	drop_records([this](const WatchEvent &event) { return event.number != tallies_.at(event.watch).tally.worst; });
	drop_records([](const WatchEvent &) { return true; });
}

std::int64_t SpentCharacters::left(std::int64_t now_usec, std::int64_t most) {
	while (!answers_.empty() && now_usec - answers_.front().at_usec >= WatchLimits::SPAN_USEC) {
		sum_ -= answers_.front().characters;
		answers_.pop_front();
	}
	return std::max<std::int64_t>(most - sum_, 0);
}

void SpentCharacters::spend(std::int64_t now_usec, std::int64_t characters) {
	answers_.push_back({ now_usec, characters });
	sum_ += characters;
}

} // namespace gubbins::remote
