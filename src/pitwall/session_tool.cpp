// The tool `session` of `Tools`: what runs, its start, its end and its time.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <system_error>
#include <utility>

#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/script_hash.h"
#include "pitwall/log_file.h"
#include "pitwall/session_texts.h"
#include "pitwall/tool_support.h"
#include "pitwall/tools.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonObject;
using remote::Session;

/// The sessions of the games that `status` asks.
template <typename Games>
std::vector<Session> sessions_of(const Games &games) {
	std::vector<Session> sessions;
	for (const auto &game : games) {
		sessions.push_back(game.session);
	}
	return sessions;
}

/// How often `status` asks the main thread of a game while it waits.
constexpr std::int64_t STATUS_LOOK_MS = 1'000;
/// The games that ended that `status` names.
constexpr std::size_t MOST_ENDED = 5;
/// What an answer shows of the output of a game that starts.
constexpr std::size_t STARTING_OUTPUT_BYTES = 1'000;

bool is_file(const std::string &path) {
	std::error_code error;
	return std::filesystem::is_regular_file(remote::path_of(path), error);
}

} // namespace

ToolAnswer Tools::session(const JsonObject &arguments, const Interest &interest) {
	const std::string action(arguments.text("action").value_or("status"));
	const std::string_view id = arguments.text("game").value_or("");
	if (action == "status") {
		if (const auto cursor = arguments.text("cursor")) {
			return pages_.next(*cursor, Pages::DEFAULT_CHARACTERS);
		}
		return status(id, arguments.flag("waits").value_or(false), arguments.number("wait_s").value_or(0), interest);
	}
	if (action == "start") {
		return start(arguments, interest);
	}
	return action == "stop" ? stop(id, arguments.number("wait_s"), interest) : control_time(action, arguments, interest);
}

std::string Tools::head_of(const Session &session, const GameReply &state) const {
	std::string head = session.id + ": ";
	if (state.code == code::GAME_ENDED) {
		// `status` waited for its end.
		return head + "ending, because it closed its link and its process is not gone yet.";
	}
	if (!state.is_good()) {
		return head + state.code + ".";
	}
	const std::string name = text_field(state, "state");
	head += name;
	if (const std::string by = text_field(state, "paused_by"); !by.empty()) {
		head += by == "agent" ? " by an agent" : " by the game itself";
	}
	// The engine counts on while the nodes stand still, so the number of a paused game says nothing.
	if (const auto frame = state.fields().number("frame"); frame.has_value() && name != "paused") {
		head += ", process frame " + std::to_string(*frame);
	}
	if (name == CRASHED) {
		head += ", and the engine still writes its report";
	} else if (const auto silent_ms = state.fields().number("silent_ms")) {
		head += ", no frame for at least " + duration_text(*silent_ms / 1000) + ", because the main thread does not answer";
	}
	head += ".";
	if (const std::string experiment = text_field(state, "experiment"); !experiment.empty()) {
		head += " " + experiment;
	}
	if (!state.other_action.empty()) {
		head += " Another agent used `" + state.other_action + "` " + duration_text(state.other_action_ms / 1000) + " ago.";
	}
	return head;
}

std::string Tools::ended_head(const Session &session) const {
	std::string head = session.id + ": ended " + duration_text(now_s() - session.ended) + " ago";
	if (const std::shared_ptr<StartedGame> game = started_.find(session)) {
		if (game->stage() == StartedGame::Stage::FAILED) {
			return head + ". " + game->problem();
		}
		if (game->was_forced()) {
			head += " by force";
		} else if (const std::optional<std::int64_t> code = game->exit_code()) {
			head += ", exit code " + std::to_string(*code);
		}
	}
	return head + ".";
}

std::vector<Session> Tools::ready_games(std::vector<Session> games) const {
	const std::vector<std::shared_ptr<StartedGame>> starting = started_.starting();
	std::erase_if(games, [&starting](const Session &game) {
		return game.ended != 0 || std::any_of(starting.begin(), starting.end(), [&game](const auto &own) { return own->value() == game.starter; });
	});
	return games;
}

void Tools::begin_kept(const std::vector<Session> &games, const Interest &interest) {
	kept_.begin_in(ready_games(games), interest);
}

std::string Tools::described(const Session &session, const KeptQuestion &question, const GameReply &state) {
	std::string line = head_of(session, state);
	const std::string file = state.is_good() ? text_field(state, "scene_file") : std::string();
	const std::string name = state.is_good() ? text_field(state, "scene") : std::string();
	line += " Scene " + (file.empty() ? (session.scene.empty() ? std::string("unknown") : session.scene) : file) + (name.empty() ? "" : " (" + name + ")") + ".";
	if (state.is_good()) {
		line += " " + count_text(state.fields().number("errors").value_or(0), "error", "errors") + ", " +
				count_text(state.fields().number("warnings").value_or(0), "warning", "warnings") + "." + pace_note(state.fields()) + fixed_time_note(state);
	}
	const std::shared_ptr<StartedGame> own = started_.find(session);
	line += " Started " + duration_text(now_s() - session.opened) + " ago" + (own != nullptr ? " by this server" : "") + ".";
	line += session.project.empty() ? " Exported." : "";
	if (own != nullptr && has_stopped(state) && state.code != code::GAME_ENDED) {
		line += own->stage() <= StartedGame::Stage::LOADING ? "\n  It has not come to its first frame yet. " : "\n  ";
		line += own->work_text();
	}
	if (!state.is_good()) {
		return line + kept_.lines(session, question, state);
	}
	if (state.fields().number("silent_ms").has_value()) {
		line += "\n  Open windows of the game: not known, because the main thread does not answer.";
		if (!state.fields().flag("sees_system_windows").value_or(false)) {
			line += "\n  Open message windows of the system: not known here.";
			line += text_field(state, "state") == "not_answering" ? " Such a window, as `OS.alert` opens one, may be the reason." : "";
		}
	}
	if (const std::string watches = text_field(state, "watches"); !watches.empty()) {
		line += "\n  Watches of agents:";
		for (std::size_t at = 0; at < watches.size();) {
			const std::size_t end = std::min(watches.find('\n', at), watches.size());
			line += "\n    " + watches.substr(at, end - at);
			at = end + 1;
		}
	}
	return line + kept_.lines(session, question, state) + state.block;
}

std::string Tools::kept_lines_of_ended(const Session &session) const {
	const std::string lines = kept_.ended_lines(session);
	return lines.empty() ? lines : redactor_for(session).redact(lines).text;
}

std::string Tools::start_text(StartedGame &game) const {
	std::string text = game.start_id() + ": ";
	if (game.stage() == StartedGame::Stage::FAILED) {
		return text + game.problem() + output_text(game, STARTING_OUTPUT_BYTES);
	}
	text += "starting for " + duration_text(game.age().count()) + ". It has not opened its Pitwall link yet. " + game.work_text();
	text += "\n  A game that never opens the link may have no godotGubbins addon, or it is not imported.";
	return text + output_text(game, STARTING_OUTPUT_BYTES);
}

std::string Tools::output_text(const StartedGame &game, std::size_t most_bytes) const {
	const std::optional<FileEnd> output = read_file_end(game.output(), most_bytes);
	if (!output.has_value()) {
		return "\n  Its output cannot be read.";
	}
	if (output->text.empty()) {
		return output->is_cut ? "\n  The end of its output has no whole line, so it is not shown." : "\n  It has written no output yet.";
	}
	return "\nThe end of its output:\n" + redacted_output(output->text);
}

std::string Tools::redacted_output(const std::string &output) const {
	Session unknown;
	unknown.project = finder_.project().folder;
	return redactor_for(unknown).redact_each(log_file_entries(output)).text;
}

std::string Tools::known_id(std::string_view id) const {
	if (const std::shared_ptr<StartedGame> own = started_.find_start(id)) {
		for (const Session &session : finder_.list()) {
			if (session.starter == own->value()) {
				return session.id;
			}
		}
	}
	return std::string(id);
}

std::shared_ptr<StartedGame> Tools::without_link(std::string_view id) const {
	const std::vector<std::shared_ptr<StartedGame>> starting = started_.without_link();
	if (!id.empty()) {
		const auto found = std::find_if(starting.begin(), starting.end(), [id](const auto &game) { return game->start_id() == id; });
		return found == starting.end() ? nullptr : *found;
	}
	const auto starts = [](const auto &game) { return game->stage() == StartedGame::Stage::NO_LINK; };
	const std::vector<Session> sessions = finder_.list();
	const bool has_running = std::any_of(sessions.begin(), sessions.end(), [](const Session &session) { return session.ended == 0; });
	return has_running || std::count_if(starting.begin(), starting.end(), starts) != 1 ? nullptr : *std::find_if(starting.begin(), starting.end(), starts);
}

std::optional<Session> Tools::pick(std::string_view id, bool ended_too, ToolAnswer &problem) const {
	const std::string known = known_id(id);
	if (const std::shared_ptr<StartedGame> game = without_link(known)) {
		problem = game->stage() == StartedGame::Stage::FAILED
				? refusal(code::START_FAILED, start_text(*game))
				: refusal(code::STARTING, game->start_id() + " has not opened its Pitwall link yet. Wait for it with session status and `wait_s`.");
		return std::nullopt;
	}
	return finder_.pick(known, ended_too, problem);
}

Session Tools::session_of_ended(const Session &session) const {
	for (Session &one : finder_.list()) {
		if (one.id == session.id && one.ended != 0) {
			return std::move(one);
		}
	}
	Session ended = session;
	ended.ended = now_s();
	return ended;
}

std::vector<Tools::Asked> Tools::games_of(std::string_view id) const {
	std::vector<Asked> games;
	for (Session &session : finder_.list()) {
		if (id.empty() || session.id == id) {
			games.push_back({ std::move(session), nullptr, {} });
		}
	}
	return games;
}

void Tools::ask_states(std::vector<Asked> &games, const std::string &question, const Interest &interest) const {
	for (Asked &game : games) {
		if (game.session.ended != 0) {
			continue;
		}
		if (game.link == nullptr) {
			game.link = GameLink::open(game.session, client_, {}, game.state);
		}
		if (game.link != nullptr) {
			game.link->send("status", question);
		}
	}
	for (Asked &game : games) {
		if (game.link != nullptr) {
			game.state = game.link->receive(GameLink::ANSWER_MS, &interest);
		}
	}
}

Tools::StepsBefore Tools::wait_while_all_run(std::string_view id, std::int64_t wait_s, const Interest &interest) const {
	const Clock::time_point until = Clock::now() + std::chrono::seconds(wait_s);
	std::vector<Asked> games = games_of(id);
	std::erase_if(games, [](const Asked &game) { return game.session.ended != 0; });
	std::vector<std::shared_ptr<StartedGame>> starting = started_.starting();
	std::erase_if(starting, [&](const auto &own) {
		return !id.empty() && own->start_id() != id && std::none_of(games.begin(), games.end(), [&](const Asked &game) { return game.session.starter == own->value(); });
	});
	const auto still_loads = [&starting](const Asked &game) {
		return game.state.code != code::GAME_ENDED && std::any_of(starting.begin(), starting.end(), [&](const auto &own) { return own->value() == game.session.starter; });
	};
	Clock::time_point next = Clock::now();
	StepsBefore steps_before;
	look_until(until, LOOK_MS, interest, [&] {
		if ((games.empty() && starting.empty()) || !std::all_of(games.begin(), games.end(), [](const Asked &game) { return remote::still_runs(game.session); })) {
			return true;
		}
		// The first frame of a game, or the failure of its start, is what this call waits for.
		if (std::any_of(starting.begin(), starting.end(), [](const auto &own) { return own->stage() > StartedGame::Stage::LOADING; })) {
			return true;
		}
		if (Clock::now() < next) {
			return false;
		}
		ask_states(games, "{}", interest);
		for (const Asked &game : games) {
			if (game.state.is_good()) {
				std::optional<std::int64_t> &steps = steps_before.try_emplace(game.session.id, game.state.fields().number("physics_frame")).first->second;
				steps = text_field(game.state, "state") == "running" ? steps : std::nullopt;
			}
		}
		next = Clock::now() + std::chrono::milliseconds(STATUS_LOOK_MS);
		return std::any_of(games.begin(), games.end(), [&still_loads](const Asked &game) { return has_stopped(game.state) && !still_loads(game); });
	});
	for (const Asked &game : games) {
		if (game.state.code == code::GAME_ENDED || !remote::still_runs(game.session)) {
			await_end(game.session, interest);
		}
	}
	return steps_before;
}

ToolAnswer Tools::status(std::string_view asked_id, bool with_waits, std::int64_t wait_s, const Interest &interest) {
	const Clock::time_point began = Clock::now();
	StepsBefore steps_before;
	if (wait_s > 0) {
		// The wait is a part of the run that they judge.
		begin_kept(sessions_of(games_of(known_id(asked_id))), interest);
		const std::int64_t begun_s = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began).count();
		steps_before = wait_while_all_run(known_id(asked_id), std::max<std::int64_t>(wait_s - begun_s, 0), interest);
	}
	// It may have its own id only since the wait.
	const std::string id = known_id(asked_id);
	const std::int64_t waited_s = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began).count();
	const Clock::time_point answers_by = began + std::chrono::milliseconds(MOST_WAIT_MS);
	// Read first: a game whose link opens now is then among the others.
	std::vector<std::shared_ptr<StartedGame>> without_link = started_.without_link();
	std::vector<Asked> games = games_of(id);
	std::erase_if(without_link, [&](const auto &own) {
		return (!id.empty() && own->start_id() != id) || std::any_of(games.begin(), games.end(), [&](const Asked &game) { return game.session.starter == own->value(); });
	});
	if (games.empty() && without_link.empty() && !id.empty()) {
		ToolAnswer problem;
		pick(id, true, problem);
		return problem;
	}
	begin_kept(sessions_of(games), interest);
	const KeptQuestion question = kept_.question();
	ask_states(games, question.arguments, interest);
	for (Asked &game : games) {
		// It closed its link instead of an answer, a moment before its process is gone.
		if (game.state.code == code::GAME_ENDED && game.session.ended == 0) {
			await_end(game.session, interest);
			if (!remote::still_runs(game.session)) {
				game.session = session_of_ended(game.session);
			}
		}
	}
	const std::int64_t tenths = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began).count() / 100;
	std::string running;
	std::string ended;
	std::size_t running_count = 0;
	std::size_t ended_count = 0;
	for (const Asked &game : games) {
		const Session &session = game.session;
		if (session.ended != 0) {
			if (++ended_count <= MOST_ENDED) {
				ended += "\n" + ended_head(session) + (session.scene.empty() ? "" : " Scene " + session.scene + ".") + kept_lines_of_ended(session);
			}
			continue;
		}
		++running_count;
		running += "\n" + described(session, question, game.state);
		if (const auto before = steps_before.find(session.id); before != steps_before.end() && before->second.has_value() && game.state.is_good() && text_field(game.state, "state") == "running" &&
				game.state.fields().number("fixed_frames").has_value()) {
			const std::int64_t steps = game.state.fields().number("physics_frame").value_or(*before->second) - *before->second;
			running += "\n  " + count_text(steps, "physics step", "physics steps") + " ran in the " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " real seconds of this wait.";
		}
		if (with_waits && game.state.is_good()) {
			// A search of a large or slow game takes many frames.
			std::optional<GameReply> waits;
			std::string loops;
			if (!has_stopped(game.state)) {
				waits = game.link->ask("waits", "{}", patience_ms(answers_by), &interest);
				// The program read the names in it itself.
				loops = redactor_for(session).redact(loops_text(*game.link, *waits, patience_ms(answers_by), interest)).text;
			}
			running += waits_text(waits, loops);
		}
	}
	std::string starting;
	std::string failed;
	std::size_t starting_count = 0;
	std::size_t failed_count = 0;
	for (const std::shared_ptr<StartedGame> &own : without_link) {
		if (own->stage() == StartedGame::Stage::NO_LINK) {
			++starting_count;
			starting += "\n" + start_text(*own);
		} else if (own->stage() == StartedGame::Stage::FAILED && ++failed_count <= MOST_ENDED) {
			failed += "\n" + start_text(*own);
		}
	}
	Reply reply;
	reply.head = (running_count == 0 ? "No running game" : count_text(static_cast<std::int64_t>(running_count), "running game", "running games")) +
			" with a Pitwall link in " + (finder_.project().name.empty() ? "this project" : finder_.project().name) + ".";
	if (starting_count > 0) {
		reply.head += " " + count_text(static_cast<std::int64_t>(starting_count), "game starts", "games start") + ".";
	}
	if (wait_s > 0) {
		reply.head += " Waited " + std::to_string(waited_s) + " of " + std::to_string(wait_s) + " s.";
	}
	running += starting;
	reply.body = running.empty() ? running : running.substr(1);
	if (!failed.empty()) {
		reply.body += (reply.body.empty() ? "" : "\n") + std::string("Did not start:") + failed;
	}
	if (!ended.empty()) {
		reply.body += (reply.body.empty() ? "" : "\n") + std::string("Ended in the last day, their logs can be read:") + ended;
	}
	return pages_.first(std::move(reply), Pages::DEFAULT_CHARACTERS);
}

std::string Tools::loops_text(GameLink &link, const GameReply &waits, std::int64_t answers_ms, const Interest &interest) {
	const FrameSignals signals{ waits.fields().flag("process_frame").value_or(false), waits.fields().flag("physics_frame").value_or(false) };
	if (!waits.is_good() || !signals.any()) {
		return {};
	}
	const std::string begins = "\n  Loops that can wait for the next frame: ";
	std::optional<ProjectScripts::Loops> found = scripts_.loops(signals, interest);
	if (!found.has_value()) {
		return {};
	}
	remote::JsonDraft draft;
	yyjson_mut_val *arguments = remote::start_object(draft);
	yyjson_mut_val *paths = yyjson_mut_obj_add_arr(draft.get(), arguments, "paths");
	yyjson_mut_val *hashes = yyjson_mut_obj_add_arr(draft.get(), arguments, "hashes");
	for (const auto &[path, hash] : found->hashes) {
		yyjson_mut_arr_add_strn(draft.get(), paths, path.data(), path.size());
		yyjson_mut_arr_add_strn(draft.get(), hashes, hash.data(), hash.size());
	}
	const GameReply reply = found->hashes.empty() ? GameReply() : link.ask("scripts", remote::written(draft), answers_ms, &interest);
	const std::string_view states = reply.fields().text("states").value_or("");
	if (!reply.is_good() || states.size() != found->hashes.size()) {
		return begins + "not known. " + reply.text;
	}
	std::map<std::string, remote::ScriptState> state_of;
	std::size_t index = 0;
	for (const auto &[path, _] : found->hashes) {
		state_of.emplace(path, static_cast<remote::ScriptState>(states[index++]));
	}
	std::erase_if(found->loops, [&state_of](const WaitLoop &loop) { return state_of.at(loop.script) == remote::ScriptState::NOT_LOADED; });
	const std::string unread = found->unread == 0 ? std::string() : "\n  " + count_text(found->unread, "file or folder", "files or folders") + " of the project could not be read, so loops may be missing.";
	return begins + loop_lines(found->loops, state_of) + unread;
}

ToolAnswer Tools::start(const JsonObject &arguments, const Interest &interest) {
	StartedGames::Request request;
	request.scene = std::string(arguments.text("scene").value_or(""));
	request.headless = arguments.flag("headless").value_or(false);
	request.in_front = arguments.flag("in_front").value_or(false);
	request.held = arguments.flag("paused").value_or(false);
	request.has_fixed_time = arguments.flag("fixed_time").value_or(false);
	request.seed = arguments.number("seed");
	for (const std::string_view argument : arguments.texts("args")) {
		request.arguments.emplace_back(argument);
	}
	// Anything else could be an argument of the engine.
	constexpr std::string_view PROJECT = "res://";
	if (!request.scene.empty() && !request.scene.starts_with(PROJECT) && !request.scene.starts_with("uid://")) {
		return refusal(remote::code::BAD_VALUE, "`scene` must start with res:// or uid://.");
	}
	if (request.scene.starts_with(PROJECT) && !is_file(finder_.project().folder + "/" + request.scene.substr(PROJECT.size()))) {
		return refusal(remote::code::NOT_FOUND, "The project has no file " + request.scene + ". Leave `scene` out for the main scene.");
	}
	const std::int64_t wait_ms = arguments.number("wait_s").has_value() ? *arguments.number("wait_s") * 1'000 : MOST_WAIT_MS;
	const std::optional<std::int64_t> limit_s = arguments.number("limit_s");
	const StartedGames::Result result = started_.start(request, limit_s.has_value() ? std::optional(std::chrono::seconds(*limit_s)) : std::nullopt, wait_ms, interest);
	if (result.game == nullptr) {
		return refusal(code::START_FAILED, result.problem + (result.output.empty() ? "" : "\nThe end of its output:\n" + redacted_output(result.output)));
	}
	if (result.game->stage() == StartedGame::Stage::NO_LINK) {
		result.game->is_announced.store(true);
		return pages_.first({ start_text(*result.game), "It goes on. Wait for it with session status and `wait_s`, or end it with session stop." }, Pages::DEFAULT_CHARACTERS);
	}
	if (!result.game->session().has_value()) {
		return refusal(code::START_FAILED, result.game->problem());
	}
	const Session &session = *result.game->session();
	GameReply state;
	const KeptQuestion question = kept_.question();
	if (const std::unique_ptr<GameLink> link = GameLink::open(session, client_, {}, state)) {
		state = link->ask("status", question.arguments, GameLink::ANSWER_MS, &interest);
	}
	if (state.code == code::GAME_ENDED) {
		return refusal(code::GAME_ENDED, session.id + " ended soon after its start. Read its logs.");
	}
	return pages_.first({ described(session, question, state) + (request.held ? hold_note(state) : std::string()) + (request.seed.has_value() ? seed_note(state, *request.seed) : std::string()) + view_note(state), {} }, Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::stop(std::string_view id, std::optional<std::int64_t> wait_s, const Interest &interest) {
	if (const std::shared_ptr<StartedGame> game = without_link(known_id(id)); game != nullptr && game->stage() == StartedGame::Stage::NO_LINK) {
		game->end_start();
		if (game->stage() == StartedGame::Stage::FAILED) {
			game->is_announced.store(false);
			return pages_.first({ game->start_id() + ": " + game->problem() + output_text(*game, STARTING_OUTPUT_BYTES), {} }, Pages::DEFAULT_CHARACTERS);
		}
	}
	ToolAnswer problem;
	const std::optional<Session> session = pick(id, false, problem);
	if (!session.has_value() || !may_hold(*session, problem)) {
		return problem;
	}
	const std::shared_ptr<StartedGame> own = started_.find(*session);
	if (own != nullptr) {
		// Its link may be about to open.
		own->end_start();
		if (own->stage() == StartedGame::Stage::FAILED) {
			return pages_.first({ session->id + ": " + own->problem() + " To read its logs, pass this id as `game`.", {} }, Pages::DEFAULT_CHARACTERS);
		}
	}
	const Clock::time_point began = Clock::now();
	const std::int64_t wait_ms = std::max(quit_ms_, wait_s.value_or(0) * 1'000);
	const Clock::time_point waits_until = began + std::chrono::milliseconds(wait_ms);
	const auto waited = [began] {
		return duration_text(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began).count());
	};
	// Its own time, so that a game has all of the time to quit that the call gives it.
	const std::optional<KeptWatches::Last> last = kept_.ask_before_end(*session, interest);
	GameReply asked;
	if (own != nullptr) {
		asked = own->lifeline().ask_to_stop(wait_ms, interest);
	} else if (const std::unique_ptr<GameLink> link = GameLink::open(*session, client_, {}, asked, {}, wait_ms, &interest)) {
		asked = link->ask("stop", "{}", patience_ms(waits_until), &interest);
	}
	// A game that ends may close the link before its answer is out.
	const bool was_asked = asked.is_good() || asked.code == code::GAME_ENDED;
	// Force is only for a game that did not quit, and never for one that had no time to answer.
	if (!was_asked && (own == nullptr || asked.code == remote::code::BUSY)) {
		return refusal_of(asked);
	}
	// A game that was slow to hear the question still has the shortest time to quit.
	const Clock::time_point quits_by = was_asked ? std::max(waits_until, Clock::now() + std::chrono::milliseconds(quit_ms_)) : Clock::now();
	look_until(quits_by, QUIT_LOOK_MS, interest, [&] { return !remote::still_runs(*session); });
	std::string how = "ended";
	if (remote::still_runs(*session)) {
		if (own == nullptr || interest.has_ended()) {
			return refusal(remote::code::NOT_ANSWERING, session->id + " was asked to quit and still runs after " + waited() + ". This server ends only the games that it started.");
		}
		how = "did not quit in " + waited() + ", and was ended by force";
		own->end_by_force(*session);
	}
	if (own != nullptr && own->was_forced() && how == "ended") {
		how = "was ended by force by another call";
	}
	std::string text = session->id + ": " + how;
	if (own != nullptr) {
		// The program that started the game ends just after it.
		const Clock::time_point ends_by = Clock::now() + std::chrono::milliseconds(quit_ms_);
		look_until(ends_by, QUIT_LOOK_MS, interest, [&] { return own->has_ended(); });
		if (!own->has_ended()) {
			own->end_starter_by_force();
		}
		if (const std::optional<std::int64_t> exit_code = own->exit_code()) {
			text += ", exit code " + std::to_string(*exit_code);
		} else if (own->was_starter_forced() && !own->was_forced()) {
			text += ". Its exit code is not known, because the program that started it did not end and was ended by force";
		}
	}
	if (last.has_value()) {
		kept_.set_last(*session, *last);
	}
	std::string kept = kept_lines_of_ended(session_of_ended(*session));
	kept.erase(0, kept.starts_with('\n') ? 1 : 0);
	return pages_.first({ text + ". To read its logs, pass this id as `game`.", std::move(kept) }, Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::control_time(const std::string &action, const JsonObject &arguments, const Interest &interest) {
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
	if (!game.has_value() || !may_hold(game->session, problem)) {
		return problem;
	}
	const std::int64_t frames = arguments.number("frames").value_or(1);
	const GameReply done = action == "step" ? game->link->ask("step", "{\"frames\":" + std::to_string(frames) + "}", MOST_WAIT_MS, &interest) : game->link->ask(action);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	const GameReply state = game->link->ask("status");
	Reply reply{ head_of(game->session, state), {} };
	if (action == "step") {
		const std::int64_t ran = done.fields().number("frames").value_or(frames);
		reply.head += " " + (ran < frames ? std::to_string(ran) + " of " : std::string()) + count_text(frames, "physics frame", "physics frames") + " ran" +
				(ran < frames ? ", because another call ended the step." : ".");
	} else if (action == "pause") {
		if (const std::int64_t always = done.fields().number("always").value_or(0); always > 0) {
			reply.head += " " + count_text(always, "node keeps running during the pause", "nodes keep running during the pause") + ":";
			reply.body = done.text;
		}
	} else if (!done.fields().flag("was_held").value_or(false)) {
		reply.head += " No agent had paused it, so nothing changed.";
	} else if (text_field(state, "state") == "running" && state.fields().number("fixed_frames").has_value()) {
		reply.head += " It has fixed time, so it now runs as fast as it can, and not in real time. For an exact number of steps, use `pause` and `step`.";
	}
	return pages_.first(std::move(reply), Pages::DEFAULT_CHARACTERS);
}

} // namespace gubbins::pitwall
