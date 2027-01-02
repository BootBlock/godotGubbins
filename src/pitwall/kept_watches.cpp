#include "pitwall/kept_watches.h"

#include <algorithm>
#include <future>
#include <iterator>
#include <utility>

#include "modules/remote/logic/json.h"
#include "pitwall/reply.h"

namespace gubbins::pitwall {

namespace {

using remote::Session;

/// Calls `work` with each index below `count`, all at once.
template <typename Work>
void at_once(std::size_t count, const Work &work) {
	std::vector<std::future<void>> others;
	for (std::size_t index = 1; index < count; ++index) {
		others.push_back(std::async(std::launch::async, [&work, index] { work(index); }));
	}
	if (count > 0) {
		work(0);
	}
	for (std::future<void> &other : others) {
		other.get();
	}
}

GameReply ask_to_begin(HeldLinks::Held &held, const KeptWatch &watch, const Interest &interest) {
	return held.link->ask("watch_on", watch.arguments, GameLink::ANSWER_MS, &interest);
}

std::string kept_line(const std::string &name, const std::string &text) {
	return "\n  " + text + " Kept watch \"" + name + "\", `each_run`: end it with `unwatch`.";
}

} // namespace

std::vector<KeptWatches::Begun> KeptWatches::keep(const std::string &name, std::string arguments, const std::vector<Session> &games, const Interest &interest, bool &is_kept) {
	const std::unique_lock orders(orders_);
	const KeptWatch watch{ name, std::move(arguments), ++last_number_ };
	std::vector<GameReply> answers(games.size());
	at_once(games.size(), [&](std::size_t index) {
		if (const std::shared_ptr<HeldLinks::Held> held = links_.hold(games[index], answers[index], &interest)) {
			const std::lock_guard asks(held->mutex);
			answers[index] = ask_to_begin(*held, watch, interest);
		}
	});
	const auto is_refused = [](const GameReply &answer) { return answer.code == remote::code::BAD_VALUE || answer.code == remote::code::NOT_FOUND; };
	const auto is_good = [](const GameReply &answer) { return answer.is_good(); };
	is_kept = std::any_of(answers.begin(), answers.end(), is_good) || std::none_of(answers.begin(), answers.end(), is_refused);
	{
		const std::lock_guard lock(mutex_);
		if (is_kept) {
			std::erase_if(watches_, [&name](const KeptWatch &one) { return one.name == name; });
			watches_.push_back(watch);
		}
		for (std::size_t index = 0; index < games.size(); ++index) {
			if (is_kept) {
				runs_.set_begun(games[index], watch, answers[index], WatchRuns::BeginsAt::LATER);
			} else if (WatchRuns::is_silent(answers[index])) {
				runs_.set_unwanted(games[index], name);
			}
		}
	}
	// A game that refused it can still have an earlier one with its name.
	at_once(games.size(), [&](std::size_t index) { settle(games[index], interest, WatchRuns::BeginsAt::LATER); });
	std::vector<Begun> begun;
	for (std::size_t index = 0; index < games.size(); ++index) {
		const GameReply &answer = answers[index];
		begun.push_back({ games[index].id, answer.code, answer.is_good() ? std::string() : answer.text, is_refused(answer), std::string(answer.fields().text("key").value_or("")) });
	}
	return begun;
}

bool KeptWatches::has(std::string_view name) const {
	const std::lock_guard lock(mutex_);
	return std::any_of(watches_.begin(), watches_.end(), [name](const KeptWatch &watch) { return watch.name == name; });
}

bool KeptWatches::is_empty() const {
	const std::lock_guard lock(mutex_);
	return watches_.empty();
}

bool KeptWatches::is_full() const {
	const std::lock_guard lock(mutex_);
	return watches_.size() >= MOST;
}

KeptWatches::Ended KeptWatches::end(const std::string &name, const Interest &interest) {
	const std::unique_lock orders(orders_);
	{
		const std::lock_guard lock(mutex_);
		std::erase_if(watches_, [&name](const KeptWatch &watch) { return name.empty() || watch.name == name; });
		runs_.end(name);
	}
	const std::vector<std::shared_ptr<HeldLinks::Held>> games = links_.running();
	std::vector<GameReply> answers(games.size());
	at_once(games.size(), [&](std::size_t index) {
		const std::lock_guard asks(games[index]->mutex);
		answers[index] = end_in(*games[index], name, interest);
	});
	Ended ended;
	for (std::size_t index = 0; index < games.size(); ++index) {
		ended.count += answers[index].fields().number("ended").value_or(0);
		if (WatchRuns::is_silent(answers[index]) && answers[index].code != code::GAME_ENDED) {
			ended.silent.push_back(games[index]->session.id);
		}
	}
	return ended;
}

bool KeptWatches::still_ends(const std::string &id, const std::string &name) const {
	const std::lock_guard lock(mutex_);
	const std::vector<std::string> names = runs_.names_to_end(id, false);
	return std::find(names.begin(), names.end(), name) != names.end();
}

GameReply KeptWatches::end_in(HeldLinks::Held &held, const std::string &name, const Interest &interest) {
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	remote::add_text(draft, asked, "client", client_);
	remote::add_text(draft, asked, "name", name);
	GameReply answer = held.link->ask("watch_off", remote::written(draft), GameLink::ANSWER_MS, &interest);
	note_ended(held.session.id, name, answer);
	return answer;
}

std::vector<KeptWatch> KeptWatches::due_in(const std::string &id) const {
	const std::lock_guard lock(mutex_);
	std::vector<KeptWatch> due;
	std::copy_if(watches_.begin(), watches_.end(), std::back_inserter(due), [&](const KeptWatch &watch) { return runs_.is_due(id, watch); });
	return due;
}

bool KeptWatches::has_work(const std::string &id) const {
	const std::lock_guard lock(mutex_);
	return !runs_.names_to_end(id, true).empty() || std::any_of(watches_.begin(), watches_.end(), [&](const KeptWatch &watch) { return runs_.is_due(id, watch); });
}

void KeptWatches::begin_in(const std::vector<Session> &games, const Interest &interest) {
	std::vector<Session> due;
	std::copy_if(games.begin(), games.end(), std::back_inserter(due), [this](const Session &game) { return has_work(game.id); });
	if (due.empty()) {
		return;
	}
	const std::shared_lock orders(orders_);
	at_once(due.size(), [&](std::size_t index) { settle(due[index], interest, WatchRuns::BeginsAt::LATER); });
}

void KeptWatches::begin_at_first_frame(const Session &game, const Interest &interest) {
	// Before the look at what is due: a new watch whose games are asked now did not know of this one.
	const std::shared_lock orders(orders_);
	{
		const std::lock_guard lock(mutex_);
		runs_.try_now(game.id);
	}
	settle(game, interest, WatchRuns::BeginsAt::FIRST_FRAME);
}

void KeptWatches::note_ended(const std::string &id, const std::string &name, const GameReply &answer) {
	const std::lock_guard lock(mutex_);
	runs_.set_ended(id, name, answer);
}

void KeptWatches::settle(const Session &game, const Interest &interest, WatchRuns::BeginsAt begins) {
	if (!has_work(game.id)) {
		return;
	}
	GameReply answer;
	const std::shared_ptr<HeldLinks::Held> held = links_.hold(game, answer, &interest);
	bool answers = held != nullptr;
	const std::unique_lock asks = answers ? std::unique_lock(held->mutex) : std::unique_lock<std::timed_mutex>();
	// What is due is read only now: another call may have done it while this one waited for the connection.
	std::vector<std::string> unwanted;
	{
		const std::lock_guard lock(mutex_);
		unwanted = runs_.names_to_end(game.id, true);
	}
	for (const std::string &name : unwanted) {
		if (answers) {
			answer = end_in(*held, name, interest);
			answers = !WatchRuns::is_silent(answer);
		}
	}
	// A game that does not answer is not asked for each of them.
	for (const KeptWatch &watch : due_in(game.id)) {
		if (answers) {
			answer = ask_to_begin(*held, watch, interest);
			answers = !WatchRuns::is_silent(answer);
		}
		const std::lock_guard lock(mutex_);
		runs_.set_begun(game, watch, answer, begins);
	}
}

KeptQuestion KeptWatches::question() const {
	const std::lock_guard lock(mutex_);
	KeptQuestion question{ "{}", WatchRuns::Clock::now() };
	if (watches_.empty()) {
		return question;
	}
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	remote::add_text(draft, asked, "client", client_);
	yyjson_mut_val *names = yyjson_mut_obj_add_arr(draft.get(), asked, "runs");
	for (const KeptWatch &watch : watches_) {
		yyjson_mut_arr_add_strncpy(draft.get(), names, watch.name.data(), watch.name.size());
	}
	question.arguments = remote::written(draft);
	return question;
}

std::string KeptWatches::lines(const Session &game, const KeptQuestion &question, const GameReply &answer) {
	const std::lock_guard lock(mutex_);
	std::string lines;
	for (const KeptWatch &watch : watches_) {
		lines += kept_line(watch.name, runs_.told(game.id, watch, question, answer));
	}
	for (const std::string &name : runs_.names_to_end(game.id, false)) {
		lines += "\n  An ended watch " + name + " may still run here, because the game did not answer. It ends with a later call.";
	}
	return lines;
}

std::optional<KeptWatches::Last> KeptWatches::ask_before_end(const Session &game, const Interest &interest) const {
	const std::shared_ptr<HeldLinks::Held> held = is_empty() ? nullptr : links_.find(game.id);
	if (held == nullptr) {
		return std::nullopt;
	}
	const WatchRuns::Clock::time_point until = WatchRuns::Clock::now() + std::chrono::milliseconds(VERDICT_MS);
	Last last{ question(), {} };
	last.answer.code = remote::code::NOT_ANSWERING;
	if (const std::unique_lock asks(held->mutex, until); asks.owns_lock()) {
		const std::int64_t left_ms = std::chrono::ceil<std::chrono::milliseconds>(until - WatchRuns::Clock::now()).count();
		last.question = question();
		last.answer = held->link->ask("status", last.question.arguments, std::max<std::int64_t>(left_ms, 0), &interest);
	}
	return last;
}

void KeptWatches::set_last(const Session &game, const Last &last) {
	const std::lock_guard lock(mutex_);
	for (const KeptWatch &watch : watches_) {
		runs_.set_last(game, watch, last.question, last.answer);
	}
}

std::string KeptWatches::ended_lines(const Session &game) const {
	const std::lock_guard lock(mutex_);
	std::string lines;
	for (const KeptWatch &watch : watches_) {
		if (const std::optional<std::string> text = runs_.told_at_end(game, watch, client_)) {
			lines += kept_line(watch.name, *text);
		}
	}
	return lines;
}

} // namespace gubbins::pitwall
