#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "pitwall/game_link.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// The connections that this program keeps open, one for each game in which its agent has watches or changed values: those
/// end in a game with the last connection of this program.
class HeldLinks {
public:
	struct Held {
		const remote::Session session;
		const std::unique_ptr<GameLink> link;
		/// Held by the call that asks through `link`.
		std::timed_mutex mutex;
	};

	/// `client` names this program.
	explicit HeldLinks(std::string client) : client_(std::move(client)) {}

	/// The connection to the game of `session`, which opens now where there is none. Null with the reason in `problem`.
	std::shared_ptr<Held> hold(const remote::Session &session, GameReply &problem, const Interest *interest = nullptr);
	/// The connection to the game `id`, or null where none is held.
	std::shared_ptr<Held> find(const std::string &id) const;
	/// Those to the games that run.
	std::vector<std::shared_ptr<Held>> running();

private:
	const std::string client_;
	mutable std::mutex mutex_;
	/// By the id of the game.
	std::map<std::string, std::shared_ptr<Held>> links_;
};

} // namespace gubbins::pitwall
