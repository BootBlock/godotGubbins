#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "modules/remote/logic/picture.h"

namespace gubbins::remote {

/// What the figures and values of a watch were around an event: a row for each time, each with one number for each column of
/// the watch.
struct WatchRecord {
	std::vector<float> values;
	std::vector<std::int64_t> times_usec;

	std::size_t bytes() const;
};

/// The picture of a moment that the person marked.
struct EventPicture {
	enum class State : std::uint8_t {
		NONE, ///< The event is not one of a person.
		NOT_ALLOWED,
		COMES,
		HERE,
		FAILED,
		GONE, ///< It went, because the room for pictures was full.
	};
	State state = State::NONE;
	std::shared_ptr<const PictureFile> file;
	/// Why it failed.
	std::string problem;
	/// How long the game stood still for a picture of this press, also for that of another agent. It stays as the picture goes.
	std::int64_t stopped_us = 0;
};

/// What a figure went over, for an event of a watch on the budgets. Each of its events can have another figure.
struct BrokenBudget {
	/// Of the watch's columns.
	std::size_t column = 0;
	double budget = 0.0;
	bool higher_is_worse = true;
	/// When the figure went over it, which is before the event comes.
	std::int64_t began_usec = 0;
};

/// One time at which a watch had something to tell: from the moment its condition became true until it was false again, or
/// a log line, a finding or a long frame, with its equals after it.
struct WatchEvent {
	static constexpr std::int64_t STILL_OPEN = -1;

	/// From 1, over all watches of the agent.
	std::int64_t number = 0;
	std::uint32_t watch = 0;
	std::int64_t began_usec = 0;
	/// When the watch noted it, from which its record counts. A broken budget began before that.
	std::int64_t noted_usec = 0;
	/// The end of an episode, or the time of the last equal one.
	std::int64_t ended_usec = STILL_OPEN;
	std::int64_t count = 1;
	/// Counts up over all events of the agent, and gets a new number with each equal one: news is what is above the last
	/// one told.
	std::int64_t change = 0;
	/// The worst value of it, or NAN for an event that has none.
	double worst = std::numeric_limits<double>::quiet_NaN();
	/// What came, in the words of the game. Empty for a condition.
	std::string text;
	/// The text goes on in the game.
	bool is_cut = false;
	std::optional<BrokenBudget> broken;
	/// It ended because its figure was no longer measured, so nobody knows whether it went on.
	bool is_lost = false;
	std::shared_ptr<const WatchRecord> record;
	EventPicture picture;

	/// Without its picture, which has a limit of its own.
	std::size_t bytes() const;
};

/// What a watch had, also of events that are no longer kept.
struct WatchTally {
	std::int64_t events = 0;
	/// Those that came while the watch was on hold.
	std::int64_t held_back = 0;
	/// The worst value of those, or NAN.
	double held_worst = std::numeric_limits<double>::quiet_NaN();
	/// The newest `WatchEvent::change` of its events.
	std::int64_t changed = 0;
	/// Those that went, and the records that went, because the memory was full.
	std::int64_t dropped = 0;
	std::int64_t records_dropped = 0;
	/// Until when it is on hold, or 0.
	std::int64_t hold_until_usec = 0;
	/// The numbers of the events that always stay, or 0. Broken budgets have no worst one, because each figure has its own unit.
	std::int64_t first = 0;
	std::int64_t worst = 0;
	std::int64_t last = 0;
};

/// The events of an agent's watches, within its limits. The main thread's. `copy` gives another thread what it needs.
class WatchEvents {
public:
	/// The time in which `most_a_minute` counts.
	static constexpr std::int64_t MINUTE_USEC = 60'000'000;
	/// The pictures that it keeps, one for all events of a press, if they fit in `most_picture_bytes`.
	static constexpr std::size_t MOST_PICTURES = 4;

	struct Limits {
		std::int64_t most_a_minute = 0;
		/// For the events and their records together.
		std::size_t most_bytes = 0;
		std::size_t most_picture_bytes = 0;
	};
	void set_limits(const Limits &limits);
	/// The same watch keeps its number for its life, and a new one gets another.
	void add_watch(std::uint32_t watch, bool higher_is_worse);
	/// Drops the watch with all its events.
	void forget_watch(std::uint32_t watch);

	/// An event of `watch` at `now_usec`. Gives its number, or 0 where it is only counted: the watch is on hold, or an equal
	/// one is kept, which then counts one more. An equal one has the same watch and the same text, which is not empty.
	std::int64_t begin(std::uint32_t watch, std::int64_t now_usec, double worst, std::string text = {}, bool is_cut = false, std::int64_t count = 1, const std::optional<BrokenBudget> &broken = {});
	/// The event `number` came once more. False where it is not kept.
	bool repeat(std::int64_t number, std::int64_t now_usec);
	/// Counts `count` events of `watch` that came too quickly to be looked at.
	void hold_back(std::uint32_t watch, std::int64_t count);
	/// An episode that began while the watch was on hold, at `began_usec`, and still goes on. Gives its number once the hold is
	/// over, and 0 before, with its worst value kept in the count.
	std::int64_t begin_held(std::uint32_t watch, std::int64_t now_usec, std::int64_t began_usec, double value, const std::optional<BrokenBudget> &broken = {});
	/// The event goes on, now with `value`.
	void go_on(std::int64_t number, double value);
	void end(std::int64_t number, std::int64_t now_usec);
	/// The same where its figure is no longer measured.
	void lose(std::int64_t number, std::int64_t now_usec);
	void add_record(std::int64_t number, std::shared_ptr<const WatchRecord> record);
	/// What became of the picture of the event `number`, if that is kept.
	void set_picture(std::int64_t number, EventPicture picture);

	const WatchTally &tally(std::uint32_t watch) const { return tallies_.at(watch).tally; }
	const std::deque<WatchEvent> &kept() const { return events_; }
	/// The event `number`, or null where it is not kept.
	const WatchEvent *find(std::int64_t number) const;
	/// Without the pictures, which have a limit of their own.
	std::size_t bytes() const { return bytes_; }

private:
	struct Watched {
		WatchTally tally;
		bool higher_is_worse = true;
		std::int64_t minute_began_usec = 0;
		std::int64_t in_minute = 0;
	};

	WatchEvent *known(std::int64_t number);
	void count_again(Watched &watched, WatchEvent &event, std::int64_t now_usec, std::int64_t count, double worst);
	static void note_held(Watched &watched, double value);
	void note_worst(Watched &watched, const WatchEvent &event);
	/// Whether the event is the first, the worst or the last of its watch.
	bool always_stays(const WatchEvent &event) const;
	/// Drops the pictures that do not fit beside the newer ones.
	void make_room_for_pictures();
	/// Drops the oldest records, then the oldest events, until the rest fits.
	void make_room();

	Limits limits_;
	std::map<std::uint32_t, Watched> tallies_;
	/// In the order of their numbers.
	std::deque<WatchEvent> events_;
	std::int64_t last_number_ = 0;
	std::int64_t last_change_ = 0;
	std::size_t bytes_ = 0;
};

/// Counts the characters that an agent got in the last `WatchLimits::SPAN_USEC`. The link's worker's.
class SpentCharacters {
public:
	/// How many of `most` are left at `now_usec`.
	std::int64_t left(std::int64_t now_usec, std::int64_t most);
	void spend(std::int64_t now_usec, std::int64_t characters);

private:
	struct Answer {
		std::int64_t at_usec = 0;
		std::int64_t characters = 0;
	};
	std::deque<Answer> answers_;
	std::int64_t sum_ = 0;
};

} // namespace gubbins::remote
