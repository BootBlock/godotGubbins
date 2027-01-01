#include "pitwall/game_link.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

#include "pitwall/reply.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonDraft;
using remote::JsonObject;
using remote::LocalClient;
using remote::ReadState;
using Clock = std::chrono::steady_clock;

/// How long a game that has all its connections may take to have one free.
constexpr std::int64_t CONNECT_MS = 2'000;
/// How soon a call that nobody waits for any more is seen.
constexpr std::int64_t INTEREST_LOOK_MS = 100;
/// How soon a game that took no connection is asked again: it has none free, or it is about to end.
constexpr std::chrono::milliseconds CONNECT_AGAIN{ 50 };

GameReply failure(const char *code, std::string text) {
	GameReply reply;
	reply.code = code;
	reply.text = std::move(text);
	return reply;
}

} // namespace

std::unique_ptr<GameLink> GameLink::open(const remote::Session &session, std::string_view client, std::string_view starter, GameReply &problem,
		remote::Rights rights, std::int64_t patience_ms, const Interest *interest) {
	const Clock::time_point began = Clock::now();
	const auto left = [began](std::int64_t most_ms) {
		return most_ms - std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began).count();
	};
	const std::int64_t connect_ms = std::max(CONNECT_MS, patience_ms);
	for (;;) {
		if (std::unique_ptr<LocalClient> socket = LocalClient::connect(session.address, std::clamp<std::int64_t>(left(connect_ms), 0, INTEREST_LOOK_MS))) {
			std::unique_ptr<GameLink> link(new GameLink(std::move(socket), session.id));
			GameReply greeting = link->greet(session.token, client, starter, rights, std::max<std::int64_t>(ANSWER_MS, left(patience_ms)), interest);
			if (greeting.is_good()) {
				return link;
			}
			// On Linux, a game that has all its connections takes one more and closes it at once.
			if (greeting.code != code::GAME_ENDED) {
				problem = std::move(greeting);
				return nullptr;
			}
		}
		if (!remote::still_runs(session)) {
			problem = failure(code::GAME_ENDED, session.id + " ended. Read its logs.");
			return nullptr;
		}
		if (left(connect_ms) <= 0 || (interest != nullptr && interest->has_ended())) {
			problem = failure(remote::code::BUSY, session.id + " has no free connection. Ask again later.");
			return nullptr;
		}
		std::this_thread::sleep_for(CONNECT_AGAIN);
	}
}

GameReply GameLink::greet(std::string_view token, std::string_view client, std::string_view starter, remote::Rights rights, std::int64_t timeout_ms, const Interest *interest) {
	JsonDraft draft;
	yyjson_mut_val *hello = remote::start_object(draft);
	yyjson_mut_obj_add_int(draft.get(), hello, "id", last_);
	remote::add_text(draft, hello, "call", "hello");
	remote::add_text(draft, hello, "token", token);
	remote::add_text(draft, hello, "client", client);
	remote::add_text(draft, hello, "starter", starter);
	yyjson_mut_obj_add_bool(draft.get(), hello, "allow_picture", rights.picture);
	yyjson_mut_obj_add_bool(draft.get(), hello, "allow_change", rights.change);
	send_json(remote::written(draft));
	return receive(timeout_ms, interest);
}

void GameLink::send(std::string_view call, std::string_view arguments) {
	JsonDraft draft;
	yyjson_mut_val *request = remote::start_object(draft);
	yyjson_mut_obj_add_int(draft.get(), request, "id", ++last_);
	remote::add_text(draft, request, "call", call);
	yyjson_mut_obj_add_val(draft.get(), request, "arguments", yyjson_mut_rawn(draft.get(), arguments.data(), arguments.size()));
	send_json(remote::written(draft));
}

void GameLink::send_json(const std::string &json) {
	std::string message;
	is_closed_ = !remote::append_message(message, json) || !socket_->send(message, ANSWER_MS);
}

GameReply GameLink::receive(std::int64_t timeout_ms, const Interest *interest) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	const auto left = [deadline] {
		return std::max<std::int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count());
	};
	if (is_closed_) {
		return failure(code::GAME_ENDED, game_ + " closed the link. Read its logs.");
	}
	for (;;) {
		const ReadState state = reader_.next();
		if (state == ReadState::WRONG_VERSION || state == ReadState::TOO_LARGE) {
			return failure(remote::code::VERSION_DIFFERS, "The pitwall program and the addon in the game are different versions. Ask the user to install the same version of both.");
		}
		if (state == ReadState::NEEDS_MORE) {
			std::string bytes;
			const LocalClient::Received received = socket_->receive(bytes, interest == nullptr ? left() : std::min(left(), INTEREST_LOOK_MS));
			if (received == LocalClient::Received::CLOSED) {
				return failure(code::GAME_ENDED, game_ + " closed the link. Read its logs.");
			}
			if (received == LocalClient::Received::TIMED_OUT) {
				if (left() > 0 && (interest == nullptr || !interest->has_ended())) {
					continue;
				}
				return failure(remote::code::NOT_ANSWERING, game_ + " did not answer in time. Read its logs.");
			}
			reader_.add(bytes);
			continue;
		}
		GameReply reply;
		reply.document = remote::read_json(reader_.json());
		const JsonObject root(yyjson_doc_get_root(reply.document.get()));
		if (root.number("id") != last_) {
			continue;
		}
		reply.text = std::string(root.text("text").value_or(""));
		reply.block = std::string(reader_.block());
		reply.redacted = root.number("redacted").value_or(0);
		reply.other_action = std::string(root.text("other_action").value_or(""));
		reply.other_action_ms = root.number("other_action_ms").value_or(0);
		if (!root.flag("ok").value_or(false)) {
			reply.code = std::string(root.text("code").value_or(remote::code::VERSION_DIFFERS));
		}
		return reply;
	}
}

} // namespace gubbins::pitwall
