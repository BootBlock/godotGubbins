#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>

#include "pitwall/game_link.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// The connection that keeps a game alive: the game ends itself soon after it closes. Several calls may ask through it, one after
/// another.
class Lifeline {
public:
	explicit Lifeline(std::unique_ptr<GameLink> link) : link_(std::move(link)) {}

	/// Asks the game to quit, again and again for `timeout_ms` while its main thread does not answer. Calls that have all other
	/// connections of the game do not stand in its way. The time includes the wait for another call that asks the same.
	GameReply ask_to_stop(std::int64_t timeout_ms, const Interest &interest);
	/// The state of the game, as `status` gives it.
	GameReply ask_state(const Interest &interest);

private:
	std::unique_ptr<GameLink> link_;
	/// Held by the call that asks.
	std::timed_mutex mutex_;
};

} // namespace gubbins::pitwall
