#include "pitwall/started_games.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <system_error>
#include <utility>

#include "modules/remote/logic/folder_files.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/log_file.h"

namespace gubbins::pitwall {

namespace {

using remote::Session;

constexpr const char *LINK_VARIABLE = "GUBBINS_PITWALL";
/// Asks the game to keep its window behind (`RemoteLink::BEHIND_ENVIRONMENT`).
constexpr const char *BEHIND_VARIABLE = "GUBBINS_PITWALL_BEHIND";
/// Asks the game to stand still before its first physics step (`RemoteLink::HELD_ENVIRONMENT`).
constexpr const char *HELD_VARIABLE = "GUBBINS_PITWALL_HELD";
/// The seed of the engine's global random numbers (`RemoteLink::SEED_ENVIRONMENT`).
constexpr const char *SEED_VARIABLE = "GUBBINS_PITWALL_SEED";
constexpr std::int64_t WATCH_MS = 2'000;
/// What an error shows of a game that did not start.
constexpr std::size_t SHOWN_OUTPUT_BYTES = 4'000;

/// Removes the output files of games that no longer have a session file, but not of one that starts now.
void remove_old_outputs(const std::string &folder, const std::vector<Session> &sessions) {
	for (const std::filesystem::path &path : remote::files_in(folder)) {
		const std::string name = remote::text_of(path.filename());
		if (remote::age_s(path) > remote::KEEP_ENDED_S &&
				std::none_of(sessions.begin(), sessions.end(), [&](const Session &one) { return !one.starter.empty() && name.starts_with(one.starter); })) {
			std::error_code ignored;
			std::filesystem::remove(path, ignored);
		}
	}
}

} // namespace

StartedGames::StartedGames(const GameFinder &finder, const std::string &folder, std::string client, std::vector<std::string> engine, StartedGame::OnFirstFrame on_first_frame) :
		finder_(finder),
		outputs_(remote::private_subfolder(folder, "outputs")),
		client_(std::move(client)),
		engine_(std::move(engine)),
		on_first_frame_(std::move(on_first_frame)) {}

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

std::shared_ptr<StartedGame> StartedGames::find(const Session &session) const {
	const std::lock_guard lock(mutex_);
	const auto found = std::find_if(games_.begin(), games_.end(), [&](const auto &game) { return game->value() == session.starter; });
	return found == games_.end() ? nullptr : *found;
}

std::shared_ptr<StartedGame> StartedGames::find_start(std::string_view start_id) const {
	const std::lock_guard lock(mutex_);
	const auto found = std::find_if(games_.begin(), games_.end(), [start_id](const auto &game) { return game->start_id() == start_id; });
	return found == games_.end() ? nullptr : *found;
}

std::vector<std::shared_ptr<StartedGame>> StartedGames::without_link() const {
	const std::lock_guard lock(mutex_);
	std::vector<std::shared_ptr<StartedGame>> games;
	std::copy_if(games_.rbegin(), games_.rend(), std::back_inserter(games), [](const auto &game) {
		const StartedGame::Stage stage = game->stage();
		return stage == StartedGame::Stage::NO_LINK || (stage == StartedGame::Stage::FAILED && game->is_announced.load() && !game->session().has_value());
	});
	return games;
}

std::vector<std::shared_ptr<StartedGame>> StartedGames::starting() const {
	const std::lock_guard lock(mutex_);
	std::vector<std::shared_ptr<StartedGame>> games;
	std::copy_if(games_.begin(), games_.end(), std::back_inserter(games), [](const auto &game) { return game->stage() <= StartedGame::Stage::LOADING; });
	return games;
}

StartedGames::Result StartedGames::start(const Request &request, std::optional<std::chrono::seconds> limit, std::int64_t wait_ms, const Interest &interest) {
	Result result;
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
	const std::string value = remote::token_text(bytes);
	auto game = std::make_shared<StartedGame>(value, output_file(value), limit);

	ChildProcess::Start start;
	start.command = engine_;
	start.command.insert(start.command.end(), { "--path", finder_.project().folder });
	if (request.headless) {
		start.command.emplace_back("--headless");
	} else if (!request.in_front) {
		start.command.insert(start.command.end(), { "--audio-driver", "Dummy" });
	}
	if (request.has_fixed_time) {
		start.command.insert(start.command.end(), { "--fixed-fps", std::to_string(physics_steps_a_second(finder_.project().folder)) });
	}
	if (!request.scene.empty()) {
		start.command.push_back(request.scene);
	}
	if (!request.arguments.empty()) {
		start.command.emplace_back("--");
		start.command.insert(start.command.end(), request.arguments.begin(), request.arguments.end());
	}
	start.folder = finder_.project().folder;
	start.output = game->output();
	start.environment = { { LINK_VARIABLE, value } };
	if (!request.headless && !request.in_front) {
		start.environment.push_back({ BEHIND_VARIABLE, "1" });
	}
	if (request.seed.has_value()) {
		start.environment.push_back({ SEED_VARIABLE, std::to_string(*request.seed) });
	}
	if (request.held) {
		start.environment.push_back({ HELD_VARIABLE, "1" });
	}
	if (!game->start(std::move(start), finder_, client_, on_first_frame_, result.problem)) {
		return result;
	}
	{
		const std::lock_guard lock(mutex_);
		games_.push_back(game);
		if (!watcher_.joinable()) {
			watcher_ = std::thread([this] { watch(); });
		}
	}
	game->wait_past(StartedGame::Stage::LOADING, wait_ms, interest);
	if (interest.has_ended() && game->stage() == StartedGame::Stage::NO_LINK) {
		// Nobody learns the name of this game.
		game->end_start();
	}
	if (game->stage() != StartedGame::Stage::FAILED) {
		result.game = std::move(game);
		return result;
	}
	result.problem = game->problem();
	result.output = read_file_end(game->output(), SHOWN_OUTPUT_BYTES).value_or(FileEnd()).text;
	if (!game->session().has_value()) {
		const std::lock_guard lock(mutex_);
		std::erase(games_, game);
	}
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
			if (!game->has_ended()) {
				game->read_work();
				cut_output(game->output(), MOST_OUTPUT_BYTES, KEPT_OUTPUT_BYTES, game->output_cut);
			}
		}
	}
}

} // namespace gubbins::pitwall
