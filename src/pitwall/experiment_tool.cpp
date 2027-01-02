// The tool `experiment`: changes of the running game that go back. The game does all of it and keeps the time. This program
// keeps one connection open for it, because the game puts everything back as the agent's last one closes.

#include "pitwall/tools.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "pitwall/tool_support.h"

namespace gubbins::pitwall {

using remote::JsonObject;

ToolAnswer Tools::experiment(const JsonObject &arguments, const Interest &interest) {
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
	if (!game.has_value()) {
		return problem;
	}
	if (GameReply refused; held_links_.hold(game->session, refused, &interest) == nullptr) {
		return refusal_of(refused);
	}
	const std::string_view action = arguments.text("action").value_or("status");
	const bool begins = action == "try" || action == "effects" || action == "reload";
	ToolAnswer not_held;
	// A game that the agent may pause stands still for the table, so that no scene moves between two turns.
	const bool is_still = action == "effects" && may_hold(game->session, not_held);
	const auto asked = [&](std::initializer_list<const char *> names) {
		remote::JsonDraft draft;
		yyjson_mut_val *object = remote::start_object(draft);
		for (const char *name : names) {
			arguments.copy(name, draft, object);
		}
		remote::add_text(draft, object, "client", client_);
		yyjson_mut_obj_add_int(draft.get(), object, "most_s", rights_.change_s);
		if (is_still) {
			yyjson_mut_obj_add_bool(draft.get(), object, "still", true);
		}
		return remote::written(draft);
	};
	// A large resource can take the game seconds to load. What that takes is no longer there for the wait after it, so that the
	// whole call stays below the longest wait.
	const Clock::time_point began = Clock::now();
	GameReply done;
	if (action != "status") {
		done = game->link->ask(action == "effects" ? "experiment_effects" : action == "reload" ? "experiment_reload" : begins ? "experiment_begin" : "experiment_end", asked({ "changes", "effects", "rows", "measure", "hold", "keep_s", "allow_connected", "files", "accept" }), begins ? MOST_WAIT_MS : GameLink::ANSWER_MS, &interest);
		if (!done.is_good()) {
			return refusal_of(done);
		}
	}
	// A measurement is worth waiting for. Values that stay for a while are there for the next call.
	const std::int64_t asked_s = arguments.number("wait_s").value_or(begins && arguments.flag("measure").value_or(true) ? MOST_WAIT_MS / 1'000 : 0);
	const std::int64_t room_s = MOST_WAIT_MS / 1'000 - std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began).count();
	const std::int64_t wait_s = std::clamp(asked_s, std::int64_t{ 0 }, std::max<std::int64_t>(room_s, 0));
	if (action == "status" || (begins && wait_s > 0)) {
		const std::string begun = std::move(done.block);
		done = game->link->ask("experiment_status", "{\"wait_s\":" + std::to_string(wait_s) + ",\"client\":\"" + client_ + "\"}", GameLink::ANSWER_MS + wait_s * 1'000, &interest);
		if (!done.is_good()) {
			return refusal_of(done);
		}
		// What the start warned of is in no later answer.
		if (const std::size_t warning = begun.find("\n`back` of"); warning != std::string::npos) {
			done.block += begun.substr(warning);
		}
	}
	const std::int64_t left_s = done.fields().number("left_s").value_or(0);
	const bool goes_on = begins && wait_s > 0 && done.fields().flag("is_running").value_or(false);
	return pages_.first({ head_of(game->session, game->link->ask("status")) + (goes_on ? " It is not over yet. Use the action `status` with `wait_s` " + std::to_string(std::min<std::int64_t>(left_s + 5, MOST_WAIT_MS / 1'000)) + "." : "") + redacted_note(done.redacted),
								std::move(done.block) },
			Pages::DEFAULT_CHARACTERS);
}

} // namespace gubbins::pitwall
