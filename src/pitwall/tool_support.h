#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

#include "pitwall/game_link.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

using Clock = std::chrono::steady_clock;

/// The longest that a call waits. An agent's client may give up on a longer one.
inline constexpr std::int64_t MOST_WAIT_MS = 50'000;
/// How often a call that waits looks at a game: for new entries, or whether it still runs. The game's main thread takes no part in that.
inline constexpr std::int64_t LOOK_MS = 200;
/// How often a game that quits is looked at.
inline constexpr std::int64_t QUIT_LOOK_MS = 20;
/// The state of a game that crashed and is not gone yet.
inline constexpr std::string_view CRASHED = "crashed";

/// Looks again every `look_ms`, until `is_over`, the time `until` or the end of the interest.
template <typename IsOver>
void look_until(Clock::time_point until, std::int64_t look_ms, const Interest &interest, const IsOver &is_over) {
	while (!is_over() && Clock::now() < until && interest.sleep(look_ms)) {
	}
}

std::string count_text(std::int64_t count, const char *one, const char *many);
/// How many private texts are gone from an answer, or empty for none.
std::string redacted_note(std::int64_t count);
ToolAnswer refusal_of(const GameReply &reply);
std::string text_field(const GameReply &reply, const char *name);
/// Whether a game that gave this answer ended, or its main thread does not answer. Any other refusal tells nothing of that.
bool has_stopped(const GameReply &state);
/// How long one answer of a game may take in a call that waits until `waits_until`: a game that is slow to answer has the
/// same time as an entry that is slow to come.
std::int64_t patience_ms(Clock::time_point waits_until);

} // namespace gubbins::pitwall
