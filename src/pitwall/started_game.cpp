#include "pitwall/started_game.h"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

#include "modules/remote/logic/path_text.h"
#include "pitwall/reply.h"

namespace gubbins::pitwall {

namespace {

using remote::Session;

/// How often the folder of the session files is looked at while a game starts, and how often its files are read even
/// where the system says that nothing in it changed: some systems keep that time only roughly.
constexpr std::int64_t LOOK_MS = 20;
constexpr std::chrono::milliseconds READ_AT_LEAST{ 500 };
/// The first frame is asked for this often at first, and then less often: a start is seen late by at most a part of its own time.
constexpr std::int64_t FIRST_FRAME_LOOK_MS = 10;
constexpr std::int64_t MOST_FIRST_FRAME_LOOK_MS = 1'000;
constexpr std::int64_t LATE_PART = 50;
/// How long one try to open the link waits. Without an answer, it is tried again.
constexpr std::int64_t OPEN_MS = 5'000;
/// The characters of the one-time value that name a game until it has an id.
constexpr std::size_t START_ID_CHARACTERS = 4;

} // namespace

StartedGame::StartedGame(std::string value, std::string output, std::optional<std::chrono::seconds> limit) :
		value_(std::move(value)),
		start_id_("starting-" + value_.substr(0, START_ID_CHARACTERS)),
		output_(std::move(output)),
		limit_(limit) {}

StartedGame::~StartedGame() {
	if (opener_.joinable()) {
		end_start();
		opener_.join();
	}
}

bool StartedGame::start(ChildProcess::Start program, const GameFinder &finder, std::string client, OnFirstFrame on_first_frame, std::string &problem) {
	program.is_tied = true;
	process_ = ChildProcess::start(program, problem);
	if (process_ == nullptr) {
		return false;
	}
	opener_ = std::thread([this, &finder, client = std::move(client), on_first_frame = std::move(on_first_frame)] {
		open_link(finder, client, on_first_frame);
		stage_.notify_all();
	});
	return true;
}

bool StartedGame::wait_past(Stage passed, std::int64_t timeout_ms, const Interest &interest) const {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	while (stage() <= passed) {
		if (Clock::now() >= deadline || !interest.sleep(LOOK_MS)) {
			return false;
		}
	}
	return true;
}

std::chrono::seconds StartedGame::age() const {
	return std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began_);
}

void StartedGame::end_start() {
	start_ends_.end();
	for (Stage now = stage(); now <= Stage::LOADING; now = stage()) {
		stage_.wait(now);
	}
}

void StartedGame::read_work() {
	const std::lock_guard lock(work_mutex_);
	work_.add(process_->work(), Clock::now());
}

std::string StartedGame::work_text() {
	read_work();
	const std::lock_guard lock(work_mutex_);
	if (!work_.has_looked()) {
		return "Its work is not measured yet.";
	}
	const ProcessWork &work = work_.work();
	return "Its processes have used " + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(work.processor).count()) + " s of processor time and read " +
			std::to_string(work.read_bytes / 1'000'000) + " MB since the start. " +
			(work_.quiet() < WorkMeter::SPAN ? "They are busy now." : "They have done almost nothing for " + duration_text(std::chrono::duration_cast<std::chrono::seconds>(work_.quiet()).count()) + ".");
}

void StartedGame::end_by_force(const Session &session) {
	was_forced_.store(true);
	end_process(session.process_id, session.process_start);
}

void StartedGame::end_starter_by_force() {
	was_starter_forced_.store(true);
	process_->end_all();
}

std::optional<std::int64_t> StartedGame::exit_code() const {
	// Until then, the thread may still write the handle.
	if (was_forced_.load() || stage() == Stage::NO_LINK) {
		return std::nullopt;
	}
	if (const std::optional<std::int64_t> code = game_ == nullptr ? std::nullopt : game_->exit_code()) {
		return code;
	}
	return was_starter_forced_.load() ? std::nullopt : process_->exit_code();
}

std::string StartedGame::limit_text() const {
	return " in " + std::to_string(limit_.value_or(std::chrono::seconds(0)).count()) + " s, the limit of this start, and was ended.";
}

std::optional<Session> StartedGame::wait_for_session(const GameFinder &finder) const {
	const std::filesystem::path folder = remote::path_of(finder.sessions_folder());
	std::filesystem::file_time_type seen{};
	Clock::time_point read_by = Clock::time_point::min();
	for (;;) {
		// Asked first: a game that wrote its file and ended at once is still found.
		const bool has_ended = process_->has_ended();
		std::error_code error;
		// Taken before the files are read, so a file that comes meanwhile changes it again.
		const std::filesystem::file_time_type changed = std::filesystem::last_write_time(folder, error);
		if (has_ended || error || changed != seen || Clock::now() >= read_by) {
			seen = changed;
			read_by = Clock::now() + READ_AT_LEAST;
			for (Session &session : remote::list_sessions(finder.sessions_folder())) {
				if (session.starter == value_) {
					return std::move(session);
				}
			}
		}
		if (has_ended || is_over_limit() || !start_ends_.sleep(LOOK_MS)) {
			return std::nullopt;
		}
	}
}

void StartedGame::open_link(const GameFinder &finder, const std::string &client, const OnFirstFrame &on_first_frame) {
	std::optional<Session> session = wait_for_session(finder);
	GameReply refused;
	if (session.has_value() && session->ended == 0) {
		process_->add(session->process_id, session->process_start);
		game_ = HeldProcess::hold(session->process_id, session->process_start);
		std::unique_ptr<GameLink> link;
		do {
			link = GameLink::open(*session, client, value_, refused, {}, OPEN_MS, &start_ends_);
		} while (link == nullptr && (refused.code == remote::code::BUSY || refused.code == remote::code::NOT_ANSWERING) && !is_over_limit() && !start_ends_.has_ended());
		if (link != nullptr) {
			lifeline_ = std::make_unique<Lifeline>(std::move(link));
			// The game watches the lifeline from now on, and may take its time to quit after this program.
			process_->let_go();
			session_ = std::move(session);
			stage_.store(Stage::LOADING);
			stage_.notify_all();
			if (wait_for_first_frame()) {
				on_first_frame(*session_, start_ends_);
				stage_.store(Stage::STARTED);
				return;
			}
			problem_ = session_->id + " did not come to its first frame" + limit_text();
			end_by_force(*session_);
			process_->end_all();
			stage_.store(Stage::FAILED);
			return;
		}
	}
	const bool has_starter_ended = process_->has_ended();
	std::optional<std::int64_t> code = game_ == nullptr ? std::nullopt : game_->exit_code();
	if (has_starter_ended || code.has_value()) {
		code = code.has_value() ? code : process_->exit_code();
		problem_ = "The game ended before it opened its link" + (code.has_value() ? " (exit code " + std::to_string(*code) + ")" : std::string()) + ".";
	} else {
		was_forced_.store(true);
		problem_ = start_ends_.has_ended() ? "The game was ended before it opened its link."
				: is_over_limit()		   ? "The game did not open its link" + limit_text()
										   : "The game did not take the link, and was ended. " + refused.text;
	}
	if (session.has_value()) {
		end_process(session->process_id, session->process_start);
	}
	if (!has_starter_ended) {
		// Once all are gone, their group's number on Linux may be that of other processes.
		process_->end_all();
	}
	stage_.store(Stage::FAILED);
}

bool StartedGame::wait_for_first_frame() {
	for (;;) {
		const GameReply state = lifeline_->ask_state(start_ends_);
		const bool is_late = state.is_good() ? state.fields().text("state") == remote::code::NOT_ANSWERING || state.fields().flag("awaits_first_step").value_or(false)
											 : state.code == remote::code::NOT_ANSWERING || state.code == remote::code::BUSY;
		const std::int64_t age_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began_).count();
		if (is_late && is_over_limit()) {
			return false;
		}
		if (!is_late || !start_ends_.sleep(std::clamp(age_ms / LATE_PART, FIRST_FRAME_LOOK_MS, MOST_FIRST_FRAME_LOOK_MS))) {
			return true;
		}
	}
}

} // namespace gubbins::pitwall
