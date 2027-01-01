#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "modules/remote/logic/json.h"
#include "modules/remote/logic/message.h"
#include "modules/remote/logic/rights.h"
#include "modules/remote/logic/session_file.h"
#include "modules/remote/platform/local_socket.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// What a game answered, or why it did not.
struct GameReply {
	/// One of `remote::code` or `code`, or empty for a good answer.
	std::string code;
	/// The answer, or the reason with the next step.
	std::string text;
	/// The bytes of a picture, or a text that is too long for `text`.
	std::string block;
	std::int64_t redacted = 0;
	/// What another client did to the game in the last minute, or empty, and how long ago.
	std::string other_action;
	std::int64_t other_action_ms = 0;

	bool is_good() const { return code.empty(); }
	/// The values by name.
	remote::JsonObject fields() const { return remote::JsonObject(yyjson_doc_get_root(document.get())).object("fields"); }

	remote::JsonDocument document;
};

/// A connection to a running game. One thread uses it.
class GameLink {
public:
	/// Longer than the desk waits for the game's main thread before it answers without it.
	static constexpr std::int64_t ANSWER_MS = 5'000;

	/// Connects to the game of `session` and gives its token. `client` names this program, and `starter` is the one-time
	/// value of a game that this program started, whose link keeps the game alive. `rights` says what the person
	/// allowed. A caller that may wait gives `patience_ms`: for so long a game may be too busy to take the
	/// connection or to greet, unless `interest` ends before. Null with the reason in `problem`.
	static std::unique_ptr<GameLink> open(const remote::Session &session, std::string_view client, std::string_view starter, GameReply &problem,
			remote::Rights rights = {}, std::int64_t patience_ms = 0, const Interest *interest = nullptr);

	/// Sends the request `call`, whose answer `receive` gives. `arguments` is a JSON object.
	void send(std::string_view call, std::string_view arguments = "{}");
	/// The answer to the last request. It stops to wait soon after the end of `interest`, where one is given.
	GameReply receive(std::int64_t timeout_ms = ANSWER_MS, const Interest *interest = nullptr);
	GameReply ask(std::string_view call, std::string_view arguments = "{}", std::int64_t timeout_ms = ANSWER_MS, const Interest *interest = nullptr) {
		send(call, arguments);
		return receive(timeout_ms, interest);
	}

private:
	GameLink(std::unique_ptr<remote::LocalClient> socket, std::string game) : socket_(std::move(socket)), game_(std::move(game)) {}
	GameReply greet(std::string_view token, std::string_view client, std::string_view starter, remote::Rights rights, std::int64_t timeout_ms, const Interest *interest);
	void send_json(const std::string &json);

	std::unique_ptr<remote::LocalClient> socket_;
	std::string game_;
	remote::MessageReader reader_{ remote::OPEN_LIMITS };
	/// The number of the last request. An answer to an earlier one came too late and is passed over.
	std::int64_t last_ = 0;
	/// The last request did not go out, because the game closed the link.
	bool is_closed_ = false;
};

} // namespace gubbins::pitwall
