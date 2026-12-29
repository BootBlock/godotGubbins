#include "pitwall/started_games.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>

#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/log_file.h"

namespace gubbins::pitwall {

namespace {

using remote::path_of;
using remote::Session;
using Clock = std::chrono::steady_clock;

constexpr const char *LINK_VARIABLE = "GUBBINS_PITWALL";
/// Asks the game to keep its window behind (`RemoteLink::BEHIND_ENVIRONMENT`).
constexpr const char *BEHIND_VARIABLE = "GUBBINS_PITWALL_BEHIND";
/// Asks the game to stand still before its first physics step (`RemoteLink::HELD_ENVIRONMENT`).
constexpr const char *HELD_VARIABLE = "GUBBINS_PITWALL_HELD";
/// The seed of the engine's global random numbers (`RemoteLink::SEED_ENVIRONMENT`).
constexpr const char *SEED_VARIABLE = "GUBBINS_PITWALL_SEED";
/// How often the folder of the session files is looked at while a game starts, and how often its files are read even
/// where the system says that nothing in it changed: some systems keep that time only roughly.
constexpr std::int64_t LOOK_MS = 20;
constexpr std::chrono::milliseconds READ_AT_LEAST{ 500 };
constexpr std::int64_t WATCH_MS = 2'000;
/// How long after an answer without the main thread the game is asked to quit again.
constexpr std::int64_t ASK_AGAIN_MS = 100;
/// What an error shows of a game that did not start.
constexpr std::size_t SHOWN_OUTPUT_BYTES = 4'000;

/// Removes the output files of games that no longer have a session file, but not of one that starts now.
void remove_old_outputs(const std::string &folder, const std::vector<Session> &sessions) {
	std::error_code error;
	const auto oldest = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(remote::KEEP_ENDED_S);
	std::filesystem::directory_iterator entry(path_of(folder), error);
	for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
		std::error_code ignored;
		const auto changed = entry->last_write_time(ignored);
		const std::string name = remote::text_of(entry->path().filename());
		if (!ignored && changed < oldest &&
				std::none_of(sessions.begin(), sessions.end(), [&](const Session &one) { return !one.starter.empty() && name.starts_with(one.starter); })) {
			std::filesystem::remove(entry->path(), ignored);
		}
	}
}

} // namespace

GameReply StartedGame::ask_to_stop(std::int64_t timeout_ms, const Interest &interest) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	std::unique_lock lock(lifeline_mutex, std::defer_lock);
	while (!lock.try_lock_for(std::chrono::milliseconds(ASK_AGAIN_MS))) {
		if (Clock::now() >= deadline || interest.has_ended()) {
			GameReply reply;
			reply.code = remote::code::NOT_ANSWERING;
			reply.text = "The game has not answered another call to stop it.";
			return reply;
		}
	}
	for (;;) {
		GameReply reply = lifeline->ask("stop", "{}", GameLink::ANSWER_MS, &interest);
		const bool is_late = reply.code == remote::code::BUSY || reply.code == remote::code::NOT_ANSWERING;
		if (!is_late || Clock::now() >= deadline || !interest.sleep(ASK_AGAIN_MS)) {
			return reply;
		}
	}
}

StartedGames::StartedGames(const GameFinder &finder, const std::string &folder, std::string client, std::vector<std::string> engine) :
		finder_(finder),
		outputs_(remote::private_subfolder(folder, "outputs")),
		client_(std::move(client)),
		engine_(std::move(engine)) {}

StartedGames::~StartedGames() {
	watch_ends_.end();
	if (watcher_.joinable()) {
		watcher_.join();
	}
}

std::string StartedGames::output_file(const std::string &value) const {
	return outputs_ + "/" + value + ".log";
}

std::string StartedGames::output_of(const Session &session) const {
	return remote::is_token(session.starter) ? output_file(session.starter) : std::string();
}

std::optional<std::int64_t> StartedGame::exit_code() const {
	if (was_forced.load()) {
		return std::nullopt;
	}
	if (const std::optional<std::int64_t> code = game == nullptr ? std::nullopt : game->exit_code()) {
		return code;
	}
	return was_starter_forced.load() ? std::nullopt : process->exit_code();
}

std::shared_ptr<StartedGame> StartedGames::find(const Session &session) const {
	const std::lock_guard lock(mutex_);
	const auto found = std::find_if(games_.begin(), games_.end(), [&](const auto &game) { return game->value == session.starter; });
	return found == games_.end() ? nullptr : *found;
}

std::optional<Session> StartedGames::wait_for_session(StartedGame &game, std::int64_t timeout_ms, const Interest &interest) const {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	const std::filesystem::path folder = path_of(finder_.sessions_folder());
	std::filesystem::file_time_type seen{};
	Clock::time_point read_by = Clock::time_point::min();
	for (;;) {
		// Asked first: a game that wrote its file and ended at once is still found.
		const bool has_ended = game.process->has_ended();
		std::error_code error;
		// Taken before the files are read, so a file that comes meanwhile changes it again.
		const std::filesystem::file_time_type changed = std::filesystem::last_write_time(folder, error);
		if (has_ended || error || changed != seen || Clock::now() >= read_by) {
			seen = changed;
			read_by = Clock::now() + READ_AT_LEAST;
			for (Session &session : remote::list_sessions(finder_.sessions_folder())) {
				if (session.starter == game.value) {
					return std::move(session);
				}
			}
		}
		if (has_ended || Clock::now() >= deadline || !interest.sleep(LOOK_MS)) {
			return std::nullopt;
		}
	}
}

StartedGames::Result StartedGames::start(const Request &request, std::int64_t timeout_ms, const Interest &interest) {
	Result result;
	const Clock::time_point began = Clock::now();
	remote::TokenBytes bytes{};
	if (outputs_.empty() || !remote::random_bytes(bytes)) {
		result.problem = "Pitwall found no private folder for this user account.";
		return result;
	}
	if (engine_.empty()) {
		result.problem = "Godot is not known. The user must start this server with --godot <file>, or set the environment variable GODOT.";
		return result;
	}
	remove_old_outputs(outputs_, remote::list_sessions(finder_.sessions_folder()));
	auto game = std::make_shared<StartedGame>();
	game->value = remote::token_text(bytes);
	game->output = output_file(game->value);

	ChildProcess::Start start;
	start.command = engine_;
	start.command.insert(start.command.end(), { "--path", finder_.project().folder });
	if (request.headless) {
		start.command.emplace_back("--headless");
	} else if (!request.in_front) {
		start.command.insert(start.command.end(), { "--audio-driver", "Dummy" });
	}
	if (!request.scene.empty()) {
		start.command.push_back(request.scene);
	}
	if (!request.arguments.empty()) {
		start.command.emplace_back("--");
		start.command.insert(start.command.end(), request.arguments.begin(), request.arguments.end());
	}
	start.folder = finder_.project().folder;
	start.output = game->output;
	start.environment = { { LINK_VARIABLE, game->value } };
	if (!request.headless && !request.in_front) {
		start.environment.push_back({ BEHIND_VARIABLE, "1" });
	}
	if (request.seed.has_value()) {
		start.environment.push_back({ SEED_VARIABLE, std::to_string(*request.seed) });
	}
	if (request.held) {
		start.environment.push_back({ HELD_VARIABLE, "1" });
	}
	game->process = ChildProcess::start(start, result.problem);
	if (game->process == nullptr) {
		return result;
	}

	std::optional<Session> session = wait_for_session(*game, timeout_ms, interest);
	if (session.has_value() && session->ended == 0) {
		GameReply refused;
		const std::int64_t left_ms = timeout_ms - std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began).count();
		game->game = HeldProcess::hold(session->process_id, session->process_start);
		game->lifeline = GameLink::open(*session, client_, game->value, refused, false, left_ms, &interest);
	}
	if (game->lifeline != nullptr) {
		result.session = std::move(session);
		const std::lock_guard lock(mutex_);
		games_.push_back(std::move(game));
		if (!watcher_.joinable()) {
			watcher_ = std::thread([this] { watch(); });
		}
		return result;
	}
	const bool has_starter_ended = game->process->has_ended();
	if (has_starter_ended || (game->game != nullptr && game->game->exit_code().has_value())) {
		const std::optional<std::int64_t> code = game->exit_code();
		if (!has_starter_ended) {
			game->process->end_all();
		}
		result.problem = "The game ended before it opened its link" + (code.has_value() ? " (exit code " + std::to_string(*code) + ")" : std::string()) + ".";
	} else if (session.has_value()) {
		game->process->end_all();
		result.problem = "The game opened its link and then no longer answered, and was ended.";
	} else {
		game->process->end_all();
		result.problem = "The game did not open its link in " + std::to_string(timeout_ms / 1000) +
				" s, and was ended. Check that the godotGubbins addon is installed in the project and imported.";
	}
	result.output = read_file_end(game->output, SHOWN_OUTPUT_BYTES).value_or(FileEnd()).text;
	return result;
}

void StartedGames::watch() {
	while (watch_ends_.sleep(WATCH_MS)) {
		std::vector<std::shared_ptr<StartedGame>> games;
		{
			const std::lock_guard lock(mutex_);
			games = games_;
		}
		for (const std::shared_ptr<StartedGame> &game : games) {
			if (!game->process->has_ended()) {
				cut_output(game->output, MOST_OUTPUT_BYTES, KEPT_OUTPUT_BYTES, game->output_cut);
			}
		}
	}
}

} // namespace gubbins::pitwall
