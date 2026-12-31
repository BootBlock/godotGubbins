#include "pitwall/lifeline.h"

#include <chrono>

namespace gubbins::pitwall {

namespace {

using Clock = std::chrono::steady_clock;

/// How long after an answer without the main thread the game is asked to quit again.
constexpr std::int64_t ASK_AGAIN_MS = 100;

} // namespace

GameReply Lifeline::ask_to_stop(std::int64_t timeout_ms, const Interest &interest) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	std::unique_lock lock(mutex_, std::defer_lock);
	while (!lock.try_lock_for(std::chrono::milliseconds(ASK_AGAIN_MS))) {
		if (Clock::now() >= deadline || interest.has_ended()) {
			GameReply reply;
			reply.code = remote::code::NOT_ANSWERING;
			reply.text = "The game has not answered another call to stop it.";
			return reply;
		}
	}
	for (;;) {
		GameReply reply = link_->ask("stop", "{}", GameLink::ANSWER_MS, &interest);
		const bool is_late = reply.code == remote::code::BUSY || reply.code == remote::code::NOT_ANSWERING;
		if (!is_late || Clock::now() >= deadline || !interest.sleep(ASK_AGAIN_MS)) {
			return reply;
		}
	}
}

GameReply Lifeline::ask_state(const Interest &interest) {
	const std::lock_guard lock(mutex_);
	return link_->ask("status", "{}", GameLink::ANSWER_MS, &interest);
}

} // namespace gubbins::pitwall
