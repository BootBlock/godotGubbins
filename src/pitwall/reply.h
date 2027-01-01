#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// The reasons that only this program gives, beside those of the link (`remote::code`).
namespace code {
inline constexpr const char *NO_GAME = "no_game";
inline constexpr const char *SEVERAL_GAMES = "several_games";
inline constexpr const char *GAME_ENDED = "game_ended";
inline constexpr const char *CURSOR_EXPIRED = "cursor_expired";
inline constexpr const char *START_FAILED = "start_failed";
/// The game that a call names, or the only one, has no link yet.
inline constexpr const char *STARTING = "starting";
/// The limit of an agent for the text of its watches is reached.
inline constexpr const char *TOO_MUCH_TEXT = "too_much_text";
} // namespace code

/// An error for the agent: the reason as a word, then one sentence with the next step.
ToolAnswer refusal(std::string_view code, std::string_view text);

/// An answer for the agent before it is cut into pages.
struct Reply {
	/// The first line, which every page repeats: the game, its state, and what else belongs to the whole answer.
	std::string head;
	std::string body;
};

/// Writes every answer that is not a refusal, and keeps the rest of a long one for the calls that ask for it. The
/// pages of one answer are cut from one copy, so nothing is lost or doubled while the game goes on.
class Pages {
public:
	using Clock = std::chrono::steady_clock;

	static constexpr std::size_t DEFAULT_CHARACTERS = 8'000;
	/// How long a copy stays after it was last asked for.
	static constexpr std::chrono::seconds KEPT{ 60 };
	/// The most text of all copies together. The oldest go first, but never the newest.
	static constexpr std::size_t MOST_BYTES = std::size_t{ 16 } << 20;

	/// Only a test gives another clock.
	explicit Pages(std::function<Clock::time_point()> now = &Clock::now) : now_(std::move(now)) {}

	/// The first page of `reply`, of at most `most_characters`.
	ToolAnswer first(Reply reply, std::size_t most_characters);
	/// The page that `cursor` names, or a refusal.
	ToolAnswer next(std::string_view cursor, std::size_t most_characters);

private:
	struct Copy {
		std::string id;
		Reply reply;
		/// The lines of the body.
		std::size_t lines = 0;
		Clock::time_point until;
	};

	/// The page of `copy` that starts at the byte `start`, and whether more follow it.
	static std::string page_of(const Copy &copy, std::size_t start, std::size_t most_characters, bool &has_more);
	void forget_old();

	std::function<Clock::time_point()> now_;
	std::mutex mutex_;
	/// The oldest first.
	std::vector<Copy> copies_;
};

} // namespace gubbins::pitwall
