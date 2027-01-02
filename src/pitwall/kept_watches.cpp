#include "pitwall/kept_watches.h"

#include <algorithm>
#include <utility>

#include "modules/remote/logic/json.h"

namespace gubbins::pitwall {

namespace {

using remote::Session;

/// How soon a game that did not begin a watch is asked again. Its own figures can come after its first frame.
constexpr std::chrono::seconds TRY_AGAIN{ 5 };
/// The games of which it is known what ran in them. `status` names fewer that ended.
constexpr std::size_t MOST_GAMES = 32;

bool has_name(const std::string &wanted, const std::string &name) {
	return wanted.empty() || wanted == name;
}

/// The line of the watch `name` in the field `runs` of a game's answer, or nothing.
std::optional<std::string> line_of(std::string_view runs, const std::string &name) {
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

/// What is known of the watch `number` in the game `id`, or null.
template <typename Games>
auto find_run(Games &games, const std::string &id, std::int64_t number) -> decltype(games.front().runs.data()) {
	const auto game = std::find_if(games.begin(), games.end(), [&id](const auto &one) { return one.session.id == id; });
	if (game == games.end()) {
		return nullptr;
	}
	const auto run = std::find_if(game->runs.begin(), game->runs.end(), [number](const auto &one) { return one.number == number; });
	return run == game->runs.end() ? nullptr : &*run;
}

std::string kept_line(const std::string &name, const std::string &text) {
	return "\n  " + text + " Kept watch \"" + name + "\", `each_run`: end it with `unwatch`.";
}

std::string not_begun(const std::string &name, const std::string &problem) {
	return "The watch " + name + " did not begin in this game: " + problem;
}

/// Why an answer of a running game has no line of a watch that began in it.
std::string why_unknown(const GameReply &state) {
	if (!state.is_good()) {
		return "Not known now: " + state.text;
	}
	if (state.fields().number("silent_ms").has_value()) {
		return "Not known now: the main thread does not answer.";
	}
	return state.fields().text("runs").has_value() ? "Not known: the game has lost this watch. It begins again with a later call."
												   : "Not known: the addon of this game is older than this server. The watch runs there for an hour. Read it with `events`.";
}

} // namespace

std::vector<KeptWatches::Begun> KeptWatches::keep(const std::string &name, std::string arguments, const std::vector<Session> &games, const Interest &interest, bool &is_kept) {
	Watch watch{ name, std::move(arguments), 0 };
	{
		const std::lock_guard lock(mutex_);
		watch.number = ++last_number_;
	}
	std::vector<Begun> begun;
	for (const Session &game : games) {
		begun.push_back(begin(watch, game, interest));
	}
	const auto is_refused = [](const Begun &one) { return one.code == remote::code::BAD_VALUE || one.code == remote::code::NOT_FOUND; };
	const auto runs = [](const Begun &one) { return one.code.empty(); };
	is_kept = std::any_of(begun.begin(), begun.end(), runs) || std::none_of(begun.begin(), begun.end(), is_refused);
	if (!is_kept) {
		return begun;
	}
	const std::lock_guard lock(mutex_);
	std::erase_if(watches_, [&name](const Watch &one) { return one.name == name; });
	watches_.push_back(watch);
	for (std::size_t index = 0; index < games.size(); ++index) {
		set_run(games[index], watch, begun[index]);
	}
	return begun;
}

bool KeptWatches::has(std::string_view name) const {
	const std::lock_guard lock(mutex_);
	return std::any_of(watches_.begin(), watches_.end(), [name](const Watch &watch) { return watch.name == name; });
}

bool KeptWatches::is_empty() const {
	const std::lock_guard lock(mutex_);
	return watches_.empty();
}

bool KeptWatches::is_full() const {
	const std::lock_guard lock(mutex_);
	return watches_.size() >= MOST;
}

std::int64_t KeptWatches::end(const std::string &name, const Interest &interest) {
	{
		const std::lock_guard lock(mutex_);
		std::erase_if(watches_, [&name](const Watch &watch) { return has_name(name, watch.name); });
	}
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	remote::add_text(draft, asked, "client", client_);
	remote::add_text(draft, asked, "name", name);
	const std::string arguments = remote::written(draft);
	std::int64_t ended = 0;
	for (const std::shared_ptr<HeldLinks::Held> &held : links_.running()) {
		const std::lock_guard lock(held->mutex);
		ended += held->link->ask("watch_off", arguments, GameLink::ANSWER_MS, &interest).fields().number("ended").value_or(0);
	}
	return ended;
}

KeptWatches::Begun KeptWatches::begin(const Watch &watch, const Session &game, const Interest &interest) {
	GameReply done;
	if (const std::shared_ptr<HeldLinks::Held> held = links_.hold(game, done, &interest)) {
		const std::lock_guard lock(held->mutex);
		done = held->link->ask("watch_on", watch.arguments, GameLink::ANSWER_MS, &interest);
	}
	return { game.id, done.code, done.is_good() ? std::string() : done.text, std::string(done.fields().text("key").value_or("")) };
}

void KeptWatches::begin_in(const Session &game, const Interest &interest) {
	std::vector<Watch> due;
	{
		const std::lock_guard lock(mutex_);
		const Clock::time_point now = Clock::now();
		for (const Watch &watch : watches_) {
			if (const Run *run = find_run(games_, game.id, watch.number); run != nullptr && (run->has_begun || now < run->tried + TRY_AGAIN)) {
				continue;
			}
			// Another call at the same time does not begin it too.
			Run &run = run_of(game, watch);
			run.tried = now;
			run.problem = run.problem.empty() ? "another call begins it now." : run.problem;
			due.push_back(watch);
		}
	}
	Begun begun;
	bool is_late = false;
	for (const Watch &watch : due) {
		// A game that does not answer is not asked for each of them.
		if (!is_late) {
			begun = begin(watch, game, interest);
			is_late = begun.code == remote::code::NOT_ANSWERING || begun.code == remote::code::BUSY;
		}
		const std::lock_guard lock(mutex_);
		set_run(game, watch, begun);
	}
}

KeptWatches::Run &KeptWatches::run_of(const Session &game, const Watch &watch) {
	if (Run *known = find_run(games_, game.id, watch.number)) {
		return *known;
	}
	auto place = std::find_if(games_.begin(), games_.end(), [&game](const Game &one) { return one.session.id == game.id; });
	if (place == games_.end()) {
		if (games_.size() >= MOST_GAMES) {
			const auto gone = std::find_if(games_.begin(), games_.end(), [](const Game &one) { return !remote::still_runs(one.session); });
			if (gone != games_.end()) {
				games_.erase(gone);
			}
		}
		games_.push_back({ game, {} });
		place = games_.end() - 1;
	}
	std::erase_if(place->runs, [&watch](const Run &one) { return one.name == watch.name; });
	Run run;
	run.name = watch.name;
	run.number = watch.number;
	return place->runs.emplace_back(std::move(run));
}

void KeptWatches::set_run(const Session &game, const Watch &watch, const Begun &begun) {
	// The agent may have ended it, or given another one with its name, while the game began it.
	if (std::none_of(watches_.begin(), watches_.end(), [&watch](const Watch &one) { return one.number == watch.number; })) {
		return;
	}
	Run &run = run_of(game, watch);
	run.tried = Clock::now();
	run.has_begun = begun.code.empty();
	run.problem = begun.problem;
}

std::string KeptWatches::question() const {
	const std::lock_guard lock(mutex_);
	if (watches_.empty()) {
		return "{}";
	}
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	remote::add_text(draft, asked, "client", client_);
	yyjson_mut_val *names = yyjson_mut_obj_add_arr(draft.get(), asked, "runs");
	for (const Watch &watch : watches_) {
		yyjson_mut_arr_add_strncpy(draft.get(), names, watch.name.data(), watch.name.size());
	}
	return remote::written(draft);
}

std::string KeptWatches::lines(const Session &game, const GameReply &state) {
	const std::lock_guard lock(mutex_);
	std::string lines;
	for (const Watch &watch : watches_) {
		Run *run = find_run(games_, game.id, watch.number);
		if (run == nullptr || !run->has_begun) {
			lines += kept_line(watch.name, not_begun(watch.name, run == nullptr ? "the next `status` tries it." : run->problem));
			continue;
		}
		const std::optional<std::string_view> runs = state.fields().text("runs");
		const std::optional<std::string> line = line_of(runs.value_or(""), watch.name);
		lines += kept_line(watch.name, line.has_value() ? *line : why_unknown(state));
		// The game answered, so it has the watch no more.
		run->has_begun = line.has_value() || !runs.has_value();
	}
	return lines;
}

void KeptWatches::ask_before_end(const Session &game, const Interest &interest) {
	const std::shared_ptr<HeldLinks::Held> held = is_empty() ? nullptr : links_.find(game.id);
	if (held == nullptr) {
		return;
	}
	const Clock::time_point until = Clock::now() + std::chrono::milliseconds(VERDICT_MS);
	GameReply state;
	state.code = remote::code::NOT_ANSWERING;
	if (const std::unique_lock asks(held->mutex, until); asks.owns_lock()) {
		const std::int64_t left_ms = std::chrono::ceil<std::chrono::milliseconds>(until - Clock::now()).count();
		state = held->link->ask("status", question(), std::max<std::int64_t>(left_ms, 0), &interest);
	}
	const std::lock_guard lock(mutex_);
	for (const Watch &watch : watches_) {
		if (Run *run = find_run(games_, game.id, watch.number); run != nullptr && run->has_begun) {
			run->last = line_of(state.fields().text("runs").value_or(""), watch.name).value_or("");
			run->was_silent = run->last.empty();
		}
	}
}

std::string KeptWatches::ended_lines(const Session &game) const {
	const std::lock_guard lock(mutex_);
	std::string lines;
	for (const Watch &watch : watches_) {
		const Run *run = find_run(games_, game.id, watch.number);
		if (run == nullptr) {
			continue;
		}
		const auto verdict = std::find_if(game.verdicts.begin(), game.verdicts.end(), [&](const remote::RunVerdict &one) { return one.client == client_ && one.watch == watch.name; });
		std::string text = verdict != game.verdicts.end() ? verdict->text
				: !run->has_begun						  ? not_begun(watch.name, run->problem)
				: !run->last.empty()					  ? run->last
				: run->was_silent						  ? "Not known: the game did not answer before its end."
														  : "Not known: the game ended without its verdict.";
		lines += kept_line(watch.name, text);
	}
	return lines;
}

} // namespace gubbins::pitwall
