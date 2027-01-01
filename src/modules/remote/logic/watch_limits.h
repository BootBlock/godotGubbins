#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace gubbins::remote {

/// What keeps the watches of an agent from filling its context or the memory of the game.
enum class WatchLimit : std::uint8_t {
	ANSWER_CHARACTERS,
	SPAN_CHARACTERS, ///< In all answers of `WatchLimits::SPAN_USEC` together.
	ANSWER_EVENTS,
	MINUTE_EVENTS, ///< New ones that a watch keeps in a minute.
	WATCHES,
	MEMORY_KIB,
	PICTURE_KIB,
	COUNT,
};

/// The limits of one agent. It can change each of them within a fixed range, and a project can set a lower highest value.
/// Nothing switches one off.
class WatchLimits {
public:
	static constexpr std::int64_t SPAN_USEC = 300'000'000;
	/// The longest time over which a call reads figures.
	static constexpr std::int64_t MOST_LAST_S = 10;

	struct Range {
		std::string_view name;
		/// The Project Setting with the highest value that an agent can set.
		const char *setting = "";
		std::string_view what;
		std::int64_t usual = 0;
		std::int64_t lowest = 0;
		std::int64_t highest = 0;
	};
	static constexpr std::array<Range, static_cast<std::size_t>(WatchLimit::COUNT)> RANGES{ {
			{ "answer_chars", "gubbins/remote/limits/answer_chars", "characters of one answer", 4'000, 500, 20'000 },
			{ "chars_in_5_min", "gubbins/remote/limits/chars_in_five_min", "characters of all answers in 5 minutes", 20'000, 2'000, 100'000 },
			{ "answer_events", "gubbins/remote/limits/answer_events", "events in one answer", 10, 1, 100 },
			{ "events_a_minute", "gubbins/remote/limits/events_a_minute", "new events that a watch keeps in a minute", 30, 1, 600 },
			{ "watches", "gubbins/remote/limits/watches", "watches at once", 8, 1, 16 },
			{ "memory_kib", "gubbins/remote/limits/memory_kib", "KiB that the game keeps for your watches", 1'024, 64, 8'192 },
			{ "picture_kib", "gubbins/remote/limits/picture_kib", "KiB that the game keeps for the pictures of moments that the user marks, at most 4", 8'192, 256, 8'192 },
	} };
	static constexpr const Range &range(WatchLimit limit) { return RANGES[static_cast<std::size_t>(limit)]; }
	/// The limit that an agent calls `name`, or `COUNT`.
	static WatchLimit named(std::string_view name);

	WatchLimits();

	std::int64_t operator[](WatchLimit limit) const { return values_[static_cast<std::size_t>(limit)]; }
	/// The highest value that the agent can set.
	std::int64_t highest(WatchLimit limit) const { return ceilings_[static_cast<std::size_t>(limit)]; }
	bool is_of_project(WatchLimit limit) const { return highest(limit) < range(limit).highest; }

	/// The project's highest value. One outside the range counts as the nearest in it.
	void set_ceiling(WatchLimit limit, std::int64_t ceiling);
	/// Changes a limit. Gives the reason where the value is outside, and then nothing changes.
	std::string set(WatchLimit limit, std::int64_t value);

private:
	using Values = std::array<std::int64_t, static_cast<std::size_t>(WatchLimit::COUNT)>;
	Values values_{};
	Values ceilings_{};
};

} // namespace gubbins::remote
