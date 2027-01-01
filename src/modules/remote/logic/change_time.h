#pragma once

#include <cstdint>
#include <string>

namespace gubbins::remote {

class JsonObject;

/// How long a change of a running game may stay. The person who starts the pitwall program sets the most, and an agent can
/// only ask for less. No value means "without an end", because a forgotten change would stay in a game that somebody plays.
struct ChangeTime {
	/// The most where the person gives none.
	static constexpr std::int64_t DEFAULT_MOST_S = 30 * 60;
	/// The highest that the person can give.
	static constexpr std::int64_t HIGHEST_MOST_S = 24 * 60 * 60;

	std::int64_t most_s = DEFAULT_MOST_S;
	/// How long this change stays.
	std::int64_t keep_s = DEFAULT_MOST_S;
};

/// Reads `most_s`, which the program adds, and `keep_s`, which the agent gives, into `time`. Without `keep_s` the change
/// stays for the most. Answers the reason where a value is not possible, or nothing.
std::string read_change_time(const JsonObject &arguments, ChangeTime &time);

} // namespace gubbins::remote
