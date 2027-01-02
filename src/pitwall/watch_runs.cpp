#include "pitwall/watch_runs.h"

#include <algorithm>
#include <utility>

#include "modules/remote/logic/message.h"
#include "pitwall/game_finder.h"
#include "pitwall/reply.h"

namespace gubbins::pitwall {

namespace {

/// The games of which it is known what ran in them. `status` names fewer that ended.
constexpr std::size_t MOST_GAMES = 32;
/// Of a watch that nobody wants: no kept watch has it.
constexpr std::int64_t NO_NUMBER = 0;

bool has_name(const std::string &wanted, const std::string &name) {
	return wanted.empty() || wanted == name;
}

/// The first of `items` for which `test` is true, or null.
template <typename Items, typename Test>
auto first_of(Items &items, const Test &test) -> decltype(items.data()) {
	const auto found = std::find_if(items.begin(), items.end(), test);
	return found == items.end() ? nullptr : &*found;
}

auto with_id(const std::string &id) {
	return [&id](const auto &game) { return game.session.id == id; };
}

/// The line of the watch `name` in the field `runs` of a game's answer, or nothing.
std::optional<std::string> line_of(const GameReply &answer, const std::string &name) {
	std::string_view runs = answer.fields().text("runs").value_or("");
	const std::string begin = name + " ";
	while (!runs.empty()) {
		const std::string_view line = runs.substr(0, runs.find('\n'));
		if (line.starts_with(begin)) {
			return std::string(line.substr(begin.size()));
		}
		runs.remove_prefix(std::min(runs.size(), line.size() + 1));
	}
	return std::nullopt;
}

std::string not_begun(const std::string &name, const std::string &problem) {
	return "The watch " + name + " did not begin in this game: " + problem;
}

/// What a watch that did not see the begin of the game says of that, after `line`.
std::string with_begin(std::string line, const std::optional<std::int64_t> &late_s) {
	return late_s.has_value() ? std::move(line) + " The watch began " + std::to_string(*late_s) + " s after the start of the game. What came before is not known." : std::move(line);
}

constexpr const char *HAD_LOST = "Not known: the game had lost this watch.";

/// Why the answer just before the end of a game has no line of a watch that began in it.
std::string why_no_last(const GameReply &answer) {
	if (!answer.is_good() || answer.fields().number("silent_ms").has_value()) {
		return "Not known: the game did not answer before its end.";
	}
	return answer.fields().text("runs").has_value() ? HAD_LOST : "Not known: the addon of this game is older than this server.";
}

/// Why an answer of a running game has no line of a watch that began in it.
std::string why_unknown(const GameReply &answer) {
	if (!answer.is_good()) {
		return "Not known now: " + answer.text;
	}
	if (answer.fields().number("silent_ms").has_value()) {
		return "Not known now: the main thread does not answer.";
	}
	return answer.fields().text("runs").has_value() ? "Not known: the game has lost this watch. It begins again with a later call."
													: "Not known: the addon of this game is older than this server. The watch runs there for an hour. Read it with `events`.";
}

} // namespace

bool WatchRuns::is_silent(const GameReply &answer) {
	return answer.code == remote::code::NOT_ANSWERING || answer.code == remote::code::BUSY || answer.code == code::GAME_ENDED;
}

const WatchRuns::Run *WatchRuns::find(const std::string &id, std::int64_t number) const {
	const Game *game = first_of(games_, with_id(id));
	return game == nullptr ? nullptr : first_of(game->runs, is_run_of(number));
}

WatchRuns::Run *WatchRuns::find(const std::string &id, std::int64_t number) {
	Game *game = first_of(games_, with_id(id));
	return game == nullptr ? nullptr : first_of(game->runs, is_run_of(number));
}

WatchRuns::Game &WatchRuns::game_of(const remote::Session &session) {
	if (Game *known = first_of(games_, with_id(session.id))) {
		return *known;
	}
	if (games_.size() >= MOST_GAMES) {
		const auto gone = std::find_if(games_.begin(), games_.end(), [](const Game &one) { return !remote::still_runs(one.session); });
		if (gone != games_.end()) {
			games_.erase(gone);
		}
	}
	return games_.emplace_back(Game{ session, {} });
}

bool WatchRuns::is_due(const std::string &id, const KeptWatch &watch) const {
	const Run *run = find(id, watch.number);
	return run == nullptr || run->state == State::LOST || (run->state != State::RUNS && Clock::now() >= run->at + try_again_);
}

std::vector<std::string> WatchRuns::names_to_end(const std::string &id, bool due_only) const {
	std::vector<std::string> names;
	if (const Game *game = first_of(games_, with_id(id))) {
		for (const Run &run : game->runs) {
			if (run.state == State::UNWANTED && (!due_only || Clock::now() >= run.at + try_again_)) {
				names.push_back(run.name);
			}
		}
	}
	return names;
}

void WatchRuns::try_now(const std::string &id) {
	if (Game *game = first_of(games_, with_id(id))) {
		for (Run &run : game->runs) {
			if (run.state != State::RUNS) {
				run.at = Clock::time_point();
			}
		}
	}
}

void WatchRuns::set_begun(const remote::Session &game, const KeptWatch &watch, const GameReply &answer, BeginsAt begins) {
	std::vector<Run> &runs = game_of(game).runs;
	const Clock::time_point now = Clock::now();
	std::erase_if(runs, [&](const Run &one) { return one.name == watch.name && (one.number == watch.number || answer.is_good() || one.state == State::REFUSED); });
	// The game may still have an earlier one with this name, whose verdict is not that of the new one.
	for (Run &run : runs) {
		if (run.name == watch.name && run.state != State::UNWANTED) {
			run.state = State::UNWANTED;
			run.at = is_silent(answer) ? now : Clock::time_point();
		}
	}
	const std::optional<std::int64_t> late_s = begins == BeginsAt::LATER ? std::optional(std::max<std::int64_t>(now_s() - game.opened, 0)) : std::nullopt;
	runs.push_back({ watch.name, watch.number, answer.is_good() ? State::RUNS : is_silent(answer) ? State::SILENT : State::REFUSED, now, answer.is_good() ? std::string() : answer.text, late_s, std::nullopt });
}

void WatchRuns::set_unwanted(const remote::Session &game, const std::string &name) {
	game_of(game).runs.push_back({ name, NO_NUMBER, State::UNWANTED, Clock::now(), {}, std::nullopt, std::nullopt });
}

void WatchRuns::end(const std::string &name) {
	for (Game &game : games_) {
		std::erase_if(game.runs, [&name](const Run &run) { return has_name(name, run.name) && run.state == State::REFUSED; });
		for (Run &run : game.runs) {
			if (has_name(name, run.name)) {
				run.state = State::UNWANTED;
				run.at = Clock::now();
			}
		}
	}
}

void WatchRuns::set_ended(const std::string &id, const std::string &name, const GameReply &answer) {
	Game *known = first_of(games_, with_id(id));
	if (known == nullptr) {
		return;
	}
	std::vector<Run> &runs = known->runs;
	if (!is_silent(answer)) {
		// Also a kept one with this name has ended there, and has to begin again.
		std::erase_if(runs, [&name](const Run &run) { return has_name(name, run.name); });
		return;
	}
	// It is not asked for each of them.
	for (Run &run : runs) {
		if (run.state == State::UNWANTED) {
			run.at = Clock::now();
		}
	}
}

void WatchRuns::set_last(const remote::Session &game, const KeptWatch &watch, const KeptQuestion &question, const GameReply &answer) {
	if (Run *run = find(game.id, watch.number); run != nullptr && run->state == State::RUNS && run->at <= question.asked) {
		const std::optional<std::string> line = line_of(answer, watch.name);
		// It is not the verdict of the run: that comes only from a game that ends by itself.
		run->last = line.has_value() ? "Before it was asked to quit: " + with_begin(*line, run->late_s) + " What came after that is not known." : why_no_last(answer);
	}
}

std::string WatchRuns::told(const std::string &id, const KeptWatch &watch, const KeptQuestion &question, const GameReply &answer) {
	Run *run = find(id, watch.number);
	if (run == nullptr) {
		return "The watch " + watch.name + " has not begun in this game yet. It begins after the first frame, or with a later call.";
	}
	if (run->state == State::SILENT || run->state == State::REFUSED) {
		return not_begun(watch.name, run->problem);
	}
	if (run->state == State::RUNS && run->at > question.asked) {
		return "Not known yet: the watch began just now.";
	}
	if (const std::optional<std::string> line = line_of(answer, watch.name)) {
		return with_begin(*line, run->late_s);
	}
	if (answer.fields().text("runs").has_value()) {
		run->state = State::LOST;
	}
	return why_unknown(answer);
}

std::optional<std::string> WatchRuns::told_at_end(const remote::Session &game, const KeptWatch &watch, std::string_view client) const {
	const Run *run = find(game.id, watch.number);
	if (run == nullptr) {
		return std::nullopt;
	}
	// The verdict in the file has only a name, so it can be that of an earlier watch.
	const std::vector<std::string> unwanted = names_to_end(game.id, false);
	const bool is_of_this = run->state != State::REFUSED && std::find(unwanted.begin(), unwanted.end(), watch.name) == unwanted.end();
	const auto verdict = std::find_if(game.verdicts.begin(), game.verdicts.end(), [&](const remote::RunVerdict &one) { return one.client == client && one.watch == watch.name; });
	if (is_of_this && verdict != game.verdicts.end()) {
		return with_begin(verdict->text, run->late_s);
	}
	if (run->state == State::SILENT || run->state == State::REFUSED) {
		return not_begun(watch.name, run->problem);
	}
	if (run->state == State::LOST) {
		return HAD_LOST;
	}
	return run->last.value_or("Not known: the game ended without its verdict.");
}

} // namespace gubbins::pitwall
