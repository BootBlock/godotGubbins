// The tool `figures`: live figures of a running game, and watches that tell when something happens in it. The game does
// both and keeps the limits. This program keeps one connection open for them, and counts the characters that it gave.

#include "pitwall/tools.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "modules/remote/logic/watch_limits.h"
#include "pitwall/tool_support.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonObject;
using remote::WatchLimit;
using remote::WatchLimits;

/// A page shorter than this has room for its first line only.
constexpr std::int64_t LEAST_PAGE = WatchLimits::range(WatchLimit::ANSWER_CHARACTERS).lowest;

std::int64_t now_usec() {
	return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
}

/// The request of the game's link that does `action`.
const char *call_of(std::string_view action) {
	if (action == "watch") {
		return "watch_on";
	}
	if (action == "unwatch") {
		return "watch_off";
	}
	if (action == "events") {
		return "watch_events";
	}
	if (action == "before") {
		return "watch_before";
	}
	return action == "limits" ? "watch_limits" : "figures";
}

/// How long the game may take for the answer: a reading and a wait take their own time.
std::int64_t patience_of(std::string_view action, const JsonObject &arguments) {
	const std::int64_t own_s = action == "figures" ? arguments.number("last_s").value_or(WatchLimits::MOST_LAST_S) : action == "events" ? arguments.number("wait_s").value_or(0) : 0;
	return GameLink::ANSWER_MS + own_s * 1'000;
}

/// What the first line says of a good answer, with the next step.
std::string note_of(std::string_view action, const JsonObject &arguments, const JsonObject &fields) {
	const auto number = [&fields](const char *name) { return fields.number(name).value_or(0); };
	if (action == "watch") {
		const std::string name(arguments.text("name").value_or(""));
		const std::string_view on = arguments.text("on").value_or("figure");
		if (const auto key = fields.text("key")) {
			return " The watch " + name + " runs for " + std::to_string(number("run_s")) + " s. The game shows a card: press " + std::string(*key) +
					" when something feels wrong. Tell the user so, and that their game gets the key too. Then use the action `events` with `wait_s`, and `number` for what came before the press.";
		}
		return " The watch " + name + " runs for " + std::to_string(number("run_s")) + " s" +
				(on == "budget" ? ". It tells what is over its budget for 2 s." : on != "figure" ? "." : fields.flag("reads_each_frame").value_or(false) ? ". It judges each frame." : ". It judges 4 times a second, over the mean of that time.") +
				" Use the action `events` with `wait_s` for what it sees.";
	}
	if (action == "unwatch") {
		return " " + count_text(number("ended"), "watch", "watches") + " ended. The action `events` still tells what came.";
	}
	if (action == "events") {
		if (!fields.number("fresh").has_value()) {
			return "";
		}
		return " " + count_text(number("running"), "watch runs", "watches run") + ", " + count_text(number("fresh"), "new event", "new events") +
				". For the record around one, give its `number`.";
	}
	if (action == "before") {
		return " The last 30 s of your watch.";
	}
	if (action == "limits") {
		return " The limits of your watches. Change them with `set`.";
	}
	return fields.number("names").has_value() ? " " + count_text(number("names"), "figure", "figures") + ". Give `names` to read some, or a part of a name with * to find them." : "";
}

} // namespace

ToolAnswer Tools::within_limits(const std::function<ToolAnswer(std::size_t)> &page) {
	std::int64_t most = 0;
	{
		const std::lock_guard lock(figures_mutex_);
		const std::int64_t left = spent_.left(now_usec(), span_characters_);
		if (left < LEAST_PAGE) {
			return refusal(code::TOO_MUCH_TEXT, "Your watches and figures gave " + std::to_string(span_characters_ - left) + " characters in 5 minutes, and the limit `chars_in_5_min` is " + std::to_string(span_characters_) +
							". The watches go on and count. Wait, use a stricter `when` or `match`, or set a higher limit.");
		}
		most = std::min(answer_characters_, left);
		// Another call at the same time has only the rest.
		spent_.spend(now_usec(), most);
	}
	ToolAnswer answer = page(static_cast<std::size_t>(most));
	const std::lock_guard lock(figures_mutex_);
	spent_.spend(now_usec(), static_cast<std::int64_t>(answer.text.size()) - most);
	return answer;
}

bool Tools::keep_link(const remote::Session &session, ToolAnswer &problem) {
	const std::lock_guard lock(figures_mutex_);
	std::erase_if(kept_links_, [](const auto &one) { return !remote::still_runs(one.second.session); });
	if (kept_links_.contains(session.id)) {
		return true;
	}
	GameReply refused;
	std::unique_ptr<GameLink> link = GameLink::open(session, client_, {}, refused);
	if (link == nullptr) {
		problem = refusal_of(refused);
		return false;
	}
	kept_links_.emplace(session.id, Reached{ session, std::move(link) });
	return true;
}

ToolAnswer Tools::figures(const JsonObject &arguments, const Interest &interest) {
	if (const auto cursor = arguments.text("cursor")) {
		return within_limits([&](std::size_t most) { return pages_.next(*cursor, most); });
	}
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem);
	if (!game.has_value() || !keep_link(game->session, problem)) {
		return problem;
	}
	const std::string action(arguments.text("action").value_or(""));
	const bool wants_picture = arguments.flag("picture").value_or(false);
	if (wants_picture && (action != "events" || !arguments.number("number").has_value())) {
		return refusal(remote::code::BAD_VALUE, "`picture` is for the action `events` with the `number` of a moment that the user marked.");
	}
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	for (const char *name : { "names", "last_s", "name", "on", "when", "values", "match", "severity", "over_ms", "key", "long_frames", "after_s", "run_s", "number", "wait_s", "set" }) {
		arguments.copy(name, draft, asked);
	}
	remote::add_text(draft, asked, "client", client_);
	if (action == "events") {
		const std::lock_guard lock(figures_mutex_);
		if (spent_.left(now_usec(), span_characters_) < LEAST_PAGE) {
			// The answer then has only the counts, and the events stay new.
			yyjson_mut_obj_add_bool(draft.get(), asked, "only_counts", true);
		}
	}
	if (action == "watch" && rights_.picture) {
		yyjson_mut_obj_add_bool(draft.get(), asked, "allow_picture", true);
	}
	GameReply done = game->link->ask(wants_picture ? "watch_picture" : call_of(action), remote::written(draft), patience_of(action, arguments), &interest);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	if (wants_picture) {
		return picture_answer(head_of(game->session, game->link->ask("status")), ", of the last frame that was drawn before the user pressed the key. The card of Pitwall at the top is not a part of the game.", done);
	}
	const JsonObject fields = done.fields();
	{
		const std::lock_guard lock(figures_mutex_);
		answer_characters_ = fields.number("answer_chars").value_or(answer_characters_);
		span_characters_ = fields.number("span_chars").value_or(span_characters_);
	}
	const std::string head = head_of(game->session, game->link->ask("status")) + note_of(action, arguments, fields) + redacted_note(done.redacted);
	done.block.erase(0, done.block.starts_with('\n') ? 1 : 0);
	// A change of a limit, and a count, never wait for the limit over 5 minutes.
	const bool has_text = !done.block.empty() && action != "limits";
	const bool is_over = action == "events" && done.block.empty();
	if (!has_text && !is_over) {
		return pages_.first({ head, std::move(done.block) }, Pages::DEFAULT_CHARACTERS);
	}
	ToolAnswer answer = within_limits([&](std::size_t most) { return pages_.first({ head, std::move(done.block) }, most); });
	if (answer.is_error) {
		answer.text = head + "\n" + answer.text;
	}
	return answer;
}

} // namespace gubbins::pitwall
