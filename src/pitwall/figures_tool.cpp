// The tool `figures`: live figures of a running game, and watches that tell when something happens in it. The game does
// both and keeps the limits. This program keeps one connection open for them, and counts the characters that it gave.

#include "pitwall/tools.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "modules/remote/logic/watch_limits.h"
#include "modules/remote/logic/watch_plan.h"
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

/// What the agent does where the person marks moments with a key.
std::string key_note(std::string_view key) {
	return "The game shows a card: press " + std::string(key) + " when something feels wrong. Tell the user so, and that their game gets the key too.";
}

/// What the first line says of a good answer, with the next step.
std::string note_of(std::string_view action, const JsonObject &arguments, const JsonObject &fields) {
	const auto number = [&fields](const char *name) { return fields.number(name).value_or(0); };
	if (action == "watch") {
		const std::string name(arguments.text("name").value_or(""));
		const std::string_view on = arguments.text("on").value_or("figure");
		if (const auto key = fields.text("key")) {
			return " The watch " + name + " runs for " + std::to_string(number("run_s")) + " s. " + key_note(*key) + " Then use the action `events` with `wait_s`, and `number` for what came before the press.";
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

std::string Tools::watch_arguments(const JsonObject &arguments, bool is_whole_run) const {
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	for (const char *name : { "names", "name", "on", "when", "values", "match", "severity", "over_ms", "key", "long_frames", "after_s", "run_s" }) {
		arguments.copy(name, draft, asked);
	}
	remote::add_text(draft, asked, "client", client_);
	if (is_whole_run) {
		yyjson_mut_obj_add_bool(draft.get(), asked, "whole_run", true);
		// For a game whose library is too old to know `whole_run`.
		yyjson_mut_obj_add_int(draft.get(), asked, "run_s", remote::WatchPlan::MOST_RUN_S);
	}
	if (rights_.picture) {
		yyjson_mut_obj_add_bool(draft.get(), asked, "allow_picture", true);
	}
	return remote::written(draft);
}

ToolAnswer Tools::keep_watch(const JsonObject &arguments, const Interest &interest) {
	if (arguments.has("game") || arguments.has("run_s")) {
		return refusal(remote::code::BAD_VALUE, "A watch with `each_run` is for every game and for the whole run, so it takes no `game` and no `run_s`.");
	}
	const std::string asked = watch_arguments(arguments, true);
	const remote::JsonDocument document = remote::read_json(asked);
	std::string fault;
	if (!remote::watch_plan(JsonObject(yyjson_doc_get_root(document.get())), fault).has_value()) {
		return refusal(remote::code::BAD_VALUE, fault);
	}
	const std::string name(arguments.text("name").value_or(""));
	if (kept_.is_full() && !kept_.has(name)) {
		return refusal(remote::code::BAD_VALUE, std::to_string(KeptWatches::MOST) + " watches are kept, and no more are possible. End one with `unwatch`.");
	}
	std::vector<remote::Session> games = finder_.list();
	std::erase_if(games, [](const remote::Session &game) { return game.ended != 0; });
	const std::vector<remote::Session> ready = ready_games(games);
	bool is_kept = false;
	const std::vector<KeptWatches::Begun> begun = kept_.keep(name, asked, ready, interest, is_kept);
	if (!is_kept) {
		// Another game can be silent, and what it says is not the reason.
		const auto refused = std::find_if(begun.begin(), begun.end(), [](const KeptWatches::Begun &one) { return one.is_refused; });
		return refusal(refused->code, refused->problem);
	}
	// A game can have come to its first frame since the list was made.
	begin_kept(finder_.list(), interest);
	std::string lines;
	for (const KeptWatches::Begun &one : begun) {
		lines += (lines.empty() ? "" : "\n") + one.game + ": " + (one.code.empty() ? "it runs there from now on. What came before is not known." + (one.key.empty() ? "" : " " + key_note(one.key)) : "it did not begin there: " + one.problem);
	}
	return pages_.first({ "The watch " + name + " is kept. It runs in each game that this server starts or finds, to the end of the game: from the first frame where this server starts the game, and in any other from the moment that it finds it. `session` start, status and stop tell what it says of the run. "
						  "It ends with `unwatch`, or with this server." +
										  std::string(games.empty() ? " No game runs now." : ready.size() < games.size() ? " A game that loads now gets it at its first frame." : ""),
								std::move(lines) },
			Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::end_kept(const JsonObject &arguments, const Interest &interest) {
	const std::string name(arguments.text("name").value_or(""));
	if (arguments.has("game")) {
		return refusal(remote::code::BAD_VALUE, name.empty() ? "You have watches with `each_run`, which are for every game. Give the `name` of one watch to end it in this game, or leave `game` out to end every watch in every game."
															 : "The watch " + name + " is for every game (`each_run`), so `unwatch` takes no `game` for it.");
	}
	const KeptWatches::Ended ended = kept_.end(name, interest);
	std::string text = (name.empty() ? "Every watch" : "The watch " + name) + " is over, and begins in no other game. " + count_text(ended.count, "watch", "watches") + " ended in the games that run.";
	for (const std::string &game : ended.silent) {
		text += " " + game + " did not answer, so a watch may still run there. Use `unwatch` again with this `game` when it answers.";
	}
	return pages_.first({ std::move(text), {} }, Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::figures(const JsonObject &arguments, const Interest &interest) {
	if (const auto cursor = arguments.text("cursor")) {
		return within_limits([&](std::size_t most) { return pages_.next(*cursor, most); });
	}
	const std::string action(arguments.text("action").value_or(""));
	const std::string name(arguments.text("name").value_or(""));
	if (arguments.flag("each_run").value_or(false)) {
		return action == "watch" ? keep_watch(arguments, interest) : refusal(remote::code::BAD_VALUE, "`each_run` is for the action `watch`.");
	}
	if (action == "watch" && kept_.has(name)) {
		return refusal(remote::code::BAD_VALUE, "The watch " + name + " is kept for each run. Use another `name`, or end it with `unwatch` first.");
	}
	if (action == "unwatch" && (name.empty() ? !kept_.is_empty() : kept_.has(name))) {
		return end_kept(arguments, interest);
	}
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
	if (!game.has_value()) {
		return problem;
	}
	if (GameReply refused; held_links_.hold(game->session, refused, &interest) == nullptr) {
		return refusal_of(refused);
	}
	if (action == "watch" && kept_.still_ends(game->session.id, name)) {
		return refusal(remote::code::NOT_ANSWERING, "The kept watch " + name + " is over, but may still run in " + game->session.id + ", which did not answer. Try again, or use another `name`.");
	}
	const bool wants_picture = arguments.flag("picture").value_or(false);
	if (wants_picture && (action != "events" || !arguments.number("number").has_value())) {
		return refusal(remote::code::BAD_VALUE, "`picture` is for the action `events` with the `number` of a moment that the user marked.");
	}
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	for (const char *part : { "names", "last_s", "name", "number", "wait_s", "set" }) {
		arguments.copy(part, draft, asked);
	}
	remote::add_text(draft, asked, "client", client_);
	if (action == "events") {
		const std::lock_guard lock(figures_mutex_);
		if (spent_.left(now_usec(), span_characters_) < LEAST_PAGE) {
			// The answer then has only the counts, and the events stay new.
			yyjson_mut_obj_add_bool(draft.get(), asked, "only_counts", true);
		}
	}
	GameReply done = game->link->ask(wants_picture ? "watch_picture" : call_of(action), action == "watch" ? watch_arguments(arguments, false) : remote::written(draft), patience_of(action, arguments), &interest);
	if (action == "unwatch") {
		kept_.note_ended(game->session.id, name, done);
	}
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
