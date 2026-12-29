#include "pitwall/tools.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <system_error>
#include <utility>

#include "core/machine_names.h"
#include "modules/remote/logic/kept_runs.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/script_hash.h"
#include "modules/remote/platform/system.h"
#include "pitwall/guides.h"
#include "pitwall/log_file.h"
#include "pitwall/run_comparison.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonObject;
using remote::Session;
using Clock = std::chrono::steady_clock;

/// The longest that a call waits. An agent's client may give up on a longer one.
constexpr std::int64_t MOST_WAIT_MS = 50'000;
/// How often a call that waits looks at a game: for new entries, or whether it still runs. The game's main thread takes no part in that.
constexpr std::int64_t LOOK_MS = 200;
/// How often `status` asks the main thread of a game while it waits.
constexpr std::int64_t STATUS_LOOK_MS = 1'000;
/// How often a call looks how far its input came. The game's main thread takes no part in that. A game may end right after an input, and
/// what the call saw last is then all that it knows.
constexpr std::int64_t INPUT_LOOK_MS = 10;
/// How often a game that starts is asked whether it has come to its first frame.
constexpr std::int64_t START_LOOK_MS = 10;
/// A healthy game whose log is silent for less than this is not worth a word.
constexpr std::int64_t LONG_SILENCE_MS = 5'000;
/// After how long without a physics step a call asks whether the game hangs.
constexpr std::chrono::milliseconds INPUT_SILENT{ 1'000 };
/// The time in which inputs must end. The rest is for the answer.
constexpr std::int64_t INPUT_MS = 40'000;
/// The state of a game that crashed and is not gone yet.
constexpr std::string_view CRASHED = "crashed";
/// How often a game that quits is looked at.
constexpr std::int64_t QUIT_LOOK_MS = 20;
/// How deep a tree is listed where the call does not say.
constexpr std::int64_t DEFAULT_DEPTH = 3;
/// The longest side of a picture where the call does not say.
constexpr std::int64_t DEFAULT_SIDE = 1'024;
/// How long `watch` waits for the end of a record, in seconds. The answer of the game may come a little after that.
constexpr std::int64_t DEFAULT_WATCH_S = 50;
constexpr std::int64_t WATCH_MARGIN_MS = 5'000;
/// How far apart two numbers with a fraction may be in `compare` where the call does not say.
constexpr double DEFAULT_TOLERANCE = 0.001;
/// The scripts, and the loops of each, that `status` names where something waits for the next frame.
constexpr std::size_t MOST_LOOP_LINES = 20;
constexpr std::size_t MOST_LOOPS_A_LINE = 8;
/// The games that ended that `status` names.
constexpr std::size_t MOST_ENDED = 5;
/// The log that the answer to an input has with it: about so many bytes of messages, without their numbers.
constexpr std::int64_t MOST_NEW_LOG_BYTES = 600;

/// A random name, by which a game tells this program from another client.
std::string client_name() {
	remote::TokenBytes bytes{};
	remote::random_bytes(bytes);
	return remote::token_text(bytes).substr(0, 16);
}

bool is_file(const std::string &path) {
	std::error_code error;
	return std::filesystem::is_regular_file(remote::path_of(path), error);
}

std::string count_text(std::int64_t count, const char *one, const char *many) {
	return std::to_string(count) + " " + (count == 1 ? one : many);
}

ToolAnswer refusal_of(const GameReply &reply) {
	return refusal(reply.code, reply.text);
}

std::string text_field(const GameReply &reply, const char *name) {
	return std::string(reply.fields().text(name).value_or(""));
}

/// That nothing was found, with the kinds of the request where they are not all, so that nobody takes them for all.
std::string none_found(const std::vector<std::string_view> &kinds, bool has_match) {
	const auto asks_for = [&kinds](std::string_view kind) { return std::find(kinds.begin(), kinds.end(), kind) != kinds.end(); };
	std::string text = kinds.empty() ? "errors or warnings" : "";
	for (const auto &[kind, name] : { std::pair("error", "errors"), std::pair("warning", "warnings"), std::pair("output", "lines of output") }) {
		if (asks_for(kind)) {
			text += (text.empty() ? "" : " or ") + std::string(name);
		}
	}
	const bool has_all = asks_for("error") && asks_for("warning") && asks_for("output");
	return "No " + (has_all ? "entries" : text) + (has_match ? " with this `match`" : "");
}

std::string redacted_note(std::int64_t count) {
	return count == 0 ? std::string() : " " + count_text(count, "path or private value was", "paths or private values were") + " rewritten.";
}

/// Looks again every `look_ms`, until `is_over`, the time `until` or the end of the interest.
template <typename IsOver>
void look_until(Clock::time_point until, std::int64_t look_ms, const Interest &interest, const IsOver &is_over) {
	while (!is_over() && Clock::now() < until && interest.sleep(look_ms)) {
	}
}

/// Whether a game that gave this answer ended, or its main thread does not answer. Any other refusal tells nothing of that.
bool has_stopped(const GameReply &state) {
	return state.is_good() ? state.fields().number("silent_ms").has_value() : state.code == code::GAME_ENDED || state.code == remote::code::NOT_ANSWERING;
}

/// Adds the entries of `text` that have `match` to `found`.
void add_entries(std::string_view text, std::string_view match, std::string &found, std::size_t &count) {
	while (!text.empty()) {
		const std::size_t end = text.find(remote::LOG_SEPARATOR);
		const std::string_view entry = text.substr(0, end);
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + remote::LOG_SEPARATOR.size());
		if (entry.find(match) != std::string_view::npos) {
			found += (found.empty() ? "" : "\n") + std::string(entry);
			++count;
		}
	}
}

/// How fast frames come, and how long the log is silent where that can say something: the game gives no frame, or no line
/// came for a while.
std::string pace_note(const JsonObject &fields) {
	std::string note;
	if (const auto frames = fields.number("frames_counted")) {
		const auto slow_ms = fields.number("slow_frame_ms");
		note += " " + count_text(*frames, "frame", "frames") +
				(slow_ms.has_value() ? " in the engine's last count, which took more than a second because of a frame of at least " + duration_text(*slow_ms / 1000) + "."
									 : " in the last second.");
	}
	if (const auto log_ms = fields.number("log_ms"); log_ms.has_value() && (*log_ms >= LONG_SILENCE_MS || fields.number("silent_ms").has_value())) {
		note += " The last log line came " + duration_text(*log_ms / 1000) + " ago.";
	}
	return note;
}

/// What a start says of the view of a game without a window.
std::string view_note(const GameReply &state) {
	if (!state.is_good() || !state.fields().number("view_width").has_value()) {
		return {};
	}
	const JsonObject fields = state.fields();
	return "\n  No window. View: " + std::to_string(fields.number("view_width").value_or(0)) + " x " + std::to_string(fields.number("view_height").value_or(0)) + " pixels, " +
			(fields.flag("has_project_size").value_or(false) ? "the project's size." : "set by the game.");
}

/// What a start says where the game does not stand still as asked.
std::string hold_note(const GameReply &state) {
	if (!state.is_good() || text_field(state, "state") == "paused") {
		return {};
	}
	return state.fields().flag("awaits_first_step").value_or(false) || text_field(state, "state") != "running"
			? "\n  Not paused yet: the game has not come to its first physics step. It stops there."
			: "\n  NOT PAUSED: the game ended the pause itself, or it runs without a SceneTree.";
}

/// What each description of a game with fixed time says, or empty.
std::string fixed_time_note(const GameReply &state) {
	const auto frames = state.fields().number("fixed_frames");
	if (!frames.has_value()) {
		return {};
	}
	const std::int64_t steps = state.fields().number("steps_a_second").value_or(0);
	return " Fixed time: " + (steps == *frames ? "one frame for each physics step, " + std::to_string(steps) + " a second of the game"
											 : std::to_string(*frames) + " frames and " + std::to_string(steps) + " physics steps a second of the game") +
			". A second of the game is not a real second.";
}

/// What a start says of the seed that it was given.
std::string seed_note(const GameReply &state, std::int64_t seed) {
	if (!state.fields().flag("has_seed").value_or(false)) {
		return "\n  Seed: not known, because the game did not say that it has it.";
	}
	return "\n  Seed " + std::to_string(seed) + " for `randi`, `randf`, `shuffle` and `pick_random`. Still random: a RandomNumberGenerator without a seed of its own, "
			"what follows `randomize()`, " + (state.fields().number("fixed_frames").has_value() ? "and threads." : "threads, and real time in `_process`.");
}

/// The lines for the open waits of a game, with `loops`, the lines for the loops that can wait. `reply` is nothing for a game whose main thread does not answer.
std::string waits_text(const std::optional<GameReply> &reply, const std::string &loops) {
	const std::string begins = "\n  Open waits: ";
	if (!reply.has_value()) {
		return begins + "not known, because the main thread does not answer.";
	}
	if (!reply->is_good()) {
		return begins + "not known. " + reply->text;
	}
	const JsonObject &fields = reply->fields();
	if (!fields.flag("is_known").value_or(false)) {
		return begins + "not known, because this engine does not show an `await` in the way that Pitwall knows.";
	}
	const std::int64_t signals = fields.number("signals").value_or(0);
	const auto shown = static_cast<std::int64_t>(std::count(reply->block.begin(), reply->block.end(), '\n'));
	std::string text = begins + std::to_string(fields.number("waits").value_or(0)) + " `await` on signals of nodes, tweens and the SceneTree";
	if (const std::int64_t frames = fields.number("frames").value_or(1); frames > 1) {
		text += ", read over " + std::to_string(frames) + " frames";
	}
	if (signals > 0) {
		text += shown < signals ? ", the first " + std::to_string(shown) + " of " + std::to_string(signals) + " signals" : std::string();
		text += (signals > 1 ? ". Probably the oldest first, because the engine numbers its objects as it makes them:" : ":") + reply->block;
		text += "\n  Which function waits: not known, because the engine does not tell it. Search the scripts for `await` and the name of the signal.";
		text += loops;
	} else {
		text += ".";
	}
	return text + "\n  Not seen: create_timer, add_user_signal, threads, C# and signals of other objects. The game may wait for one of those.";
}

/// The loops of the scripts that a game has loaded, one line for each script. Those with a `while` come first: such a loop can go
/// on without an end.
std::string loop_lines(const std::vector<WaitLoop> &loops, const std::map<std::string, remote::ScriptState> &state_of) {
	struct Script {
		const std::string *path = nullptr;
		bool has_while = false;
		std::vector<const WaitLoop *> loops;
	};
	std::vector<Script> scripts;
	for (const WaitLoop &loop : loops) {
		if (scripts.empty() || *scripts.back().path != loop.script) {
			scripts.push_back({ &loop.script, false, {} });
		}
		scripts.back().has_while = scripts.back().has_while || loop.is_in_while;
		scripts.back().loops.push_back(&loop);
	}
	constexpr const char *NOT_SEEN = "\n  This search may miss: scripts of an exported game, scripts inside a scene file or made while the game runs, C#, a signal in "
									 "a variable, and a loop that is more than one call away.";
	if (scripts.empty()) {
		return std::string("none found in the loaded scripts.") + NOT_SEEN;
	}
	std::stable_partition(scripts.begin(), scripts.end(), [](const Script &script) { return script.has_while; });
	std::string text = count_text(static_cast<std::int64_t>(loops.size()), "place", "places") + " in " + count_text(static_cast<std::int64_t>(scripts.size()), "loaded script", "loaded scripts");
	text += scripts.size() > MOST_LOOP_LINES ? ", the first " + std::to_string(MOST_LOOP_LINES) + " scripts." : ".";
	text += " Scripts with a `while` loop first. Nothing here shows that one of them waits now:";
	bool has_name_only = false;
	for (std::size_t index = 0; index < std::min(scripts.size(), MOST_LOOP_LINES); ++index) {
		Script &script = scripts[index];
		std::stable_partition(script.loops.begin(), script.loops.end(), [](const WaitLoop *loop) { return loop->is_in_while; });
		text += "\n    " + *script.path + ": ";
		for (std::size_t place = 0; place < std::min(script.loops.size(), MOST_LOOPS_A_LINE); ++place) {
			const WaitLoop &loop = *script.loops[place];
			text += (place == 0 ? "line " : ", ") + std::to_string(loop.line) + (loop.is_in_while ? " while" : " for");
			text += loop.calls.empty() ? "" : " (" + loop.calls + (loop.is_name_only ? "?)" : ")");
			has_name_only = has_name_only || loop.is_name_only;
		}
		if (script.loops.size() > MOST_LOOPS_A_LINE) {
			text += " and " + std::to_string(script.loops.size() - MOST_LOOPS_A_LINE) + " more";
		}
		const remote::ScriptState state = state_of.at(*script.path);
		text += state == remote::ScriptState::DIFFERS ? ". The file changed after the game loaded it, so the lines may differ"
				: state == remote::ScriptState::NO_TEXT ? ". The game has no text of it, so the lines are those of the file in the project"
														: "";
	}
	text += "\n  A name in brackets is the function that the loop calls and that waits.";
	text += has_name_only ? " With a ?, the loop calls a function of this name, and it may be another one." : "";
	return text + NOT_SEEN;
}

/// What the first line of an answer says of a record.
std::string watch_note(const JsonObject &fields) {
	const auto number = [&fields](const char *name) { return fields.number(name).value_or(0); };
	const std::int64_t steps = number("steps");
	const bool runs = fields.flag("runs").value_or(false);
	std::string note = " " + std::to_string(steps) + (steps < number("wanted") ? " of " + std::to_string(number("wanted")) : std::string()) +
			(number("wanted") == 1 ? " physics step" : " physics steps") + " recorded";
	if (steps > 0) {
		note += ", physics frames " + std::to_string(number("first_frame")) + " to " + std::to_string(number("last_frame"));
	}
	note += runs ? fields.flag("held").value_or(false) ? ". The game is paused, so the record waits. Use `session` step or `input`, then `read`."
														: ". The record goes on. Use `read` to wait for its end."
				 : ".";
	if (steps == 0) {
		return note;
	}
	if (const std::int64_t outside = number("outside"); outside > 0) {
		note += " " + std::to_string(outside) + " of " + count_text(number("ranged"), "value", "values") + " with a range left it.";
	}
	if (const std::int64_t not_finite = number("not_finite"); not_finite > 0) {
		note += " " + count_text(not_finite, "value", "values") + " had steps with no finite number.";
	}
	if (const std::int64_t dropped = number("dropped"); dropped > 0) {
		note += " The lines of the first " + count_text(dropped, "step", "steps") + " are dropped, because a record keeps 500,000 numbers. The figures cover every step.";
	}
	if (const std::optional<std::int64_t> lines = fields.number("lines")) {
		const std::int64_t first = number("first_line");
		note += first > steps ? std::string(" These steps are not recorded yet.")
				: *lines == 0 ? std::string(" No line of these steps is left.")
							  : " Lines of the steps " + std::to_string(first) + " to " + std::to_string(first + *lines - 1) + ".";
	}
	const std::int64_t step_ns = number("step_ns");
	return note + " The record took " + (step_ns < 1'000 ? "less than 1" : std::to_string((step_ns + 500) / 1'000)) + " us a step.";
}

/// How long one answer of a game may take in a call that waits until `waits_until`: a game that is slow to answer has the
/// same time as an entry that is slow to come.
std::int64_t patience_ms(Clock::time_point waits_until) {
	return std::max<std::int64_t>(GameLink::ANSWER_MS, std::chrono::ceil<std::chrono::milliseconds>(waits_until - Clock::now()).count());
}

} // namespace

Tools::Tools(Options options) :
		finder_(std::move(options.project), options.folder, options.read_only),
		client_(client_name()),
		started_(finder_, options.folder, client_, std::move(options.engine)),
		scripts_(finder_.project().folder),
		quit_ms_(options.quit_ms),
		allows_picture_(options.allows_picture),
		allows_hold_(options.allows_hold),
		names_(machine_redaction_inputs()) {}

ToolAnswer Tools::run(const std::string &name, const JsonObject &arguments, const Interest &interest) {
	if (name == "guide") {
		return guide_answer(arguments.text("topic").value_or(""), arguments.text("section").value_or(""));
	}
	if (name == "logs") {
		return logs(arguments, interest);
	}
	if (name == "watch") {
		return watch(arguments, interest);
	}
	if (name == "input") {
		return input(arguments, interest);
	}
	return name == "inspect" ? inspect(arguments, interest) : session(arguments, interest);
}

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
	if (!state.other_action.empty()) {
		head += " Another agent used `" + state.other_action + "` " + duration_text(state.other_action_ms / 1000) + " ago.";
	}
	return head;
}

std::string Tools::ended_head(const Session &session) const {
	std::string head = session.id + ": ended " + duration_text(now_s() - session.ended) + " ago";
	if (const std::shared_ptr<StartedGame> game = started_.find(session)) {
		if (game->was_forced.load()) {
			head += " by force";
		} else if (const std::optional<std::int64_t> code = game->exit_code()) {
			head += ", exit code " + std::to_string(*code);
		}
	}
	return head + ".";
}

std::string Tools::described(const Session &session, const GameReply &state) const {
	std::string line = head_of(session, state);
	const std::string file = state.is_good() ? text_field(state, "scene_file") : std::string();
	const std::string name = state.is_good() ? text_field(state, "scene") : std::string();
	line += " Scene " + (file.empty() ? (session.scene.empty() ? std::string("unknown") : session.scene) : file) + (name.empty() ? "" : " (" + name + ")") + ".";
	if (state.is_good()) {
		line += " " + count_text(state.fields().number("errors").value_or(0), "error", "errors") + ", " +
				count_text(state.fields().number("warnings").value_or(0), "warning", "warnings") + "." + pace_note(state.fields()) + fixed_time_note(state);
	}
	line += " Started " + duration_text(now_s() - session.opened) + " ago" + (started_.find(session) != nullptr ? " by this server" : "") + ".";
	line += session.project.empty() ? " Exported." : "";
	if (!state.is_good()) {
		return line;
	}
	if (state.fields().number("silent_ms").has_value()) {
		line += "\n  Open windows of the game: not known, because the main thread does not answer.";
		if (!state.fields().flag("sees_system_windows").value_or(false)) {
			line += "\n  Open message windows of the system: not known here.";
			line += text_field(state, "state") == "not_answering" ? " Such a window, as `OS.alert` opens one, may be the reason." : "";
		}
	}
	return line + state.block;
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

void Tools::ask_states(std::vector<Asked> &games, const Interest &interest) const {
	for (Asked &game : games) {
		if (game.session.ended != 0) {
			continue;
		}
		if (game.link == nullptr) {
			game.link = GameLink::open(game.session, client_, {}, game.state);
		}
		if (game.link != nullptr) {
			game.link->send("status");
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
	Clock::time_point next = Clock::now();
	StepsBefore steps_before;
	look_until(until, LOOK_MS, interest, [&] {
		if (games.empty() || !std::all_of(games.begin(), games.end(), [](const Asked &game) { return remote::still_runs(game.session); })) {
			return true;
		}
		if (Clock::now() < next) {
			return false;
		}
		ask_states(games, interest);
		for (const Asked &game : games) {
			if (game.state.is_good()) {
				std::optional<std::int64_t> &steps = steps_before.try_emplace(game.session.id, game.state.fields().number("physics_frame")).first->second;
				steps = text_field(game.state, "state") == "running" ? steps : std::nullopt;
			}
		}
		next = Clock::now() + std::chrono::milliseconds(STATUS_LOOK_MS);
		return std::any_of(games.begin(), games.end(), [](const Asked &game) { return has_stopped(game.state); });
	});
	for (const Asked &game : games) {
		if (game.state.code == code::GAME_ENDED || !remote::still_runs(game.session)) {
			await_end(game.session, interest);
		}
	}
	return steps_before;
}

ToolAnswer Tools::status(std::string_view id, bool with_waits, std::int64_t wait_s, const Interest &interest) {
	const Clock::time_point began = Clock::now();
	StepsBefore steps_before;
	if (wait_s > 0) {
		steps_before = wait_while_all_run(id, wait_s, interest);
	}
	const std::int64_t waited_s = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began).count();
	const Clock::time_point answers_by = began + std::chrono::milliseconds(MOST_WAIT_MS);
	std::vector<Asked> games = games_of(id);
	if (games.empty() && !id.empty()) {
		ToolAnswer problem;
		finder_.pick(id, true, problem);
		return problem;
	}
	ask_states(games, interest);
	for (Asked &game : games) {
		// It closed its link instead of an answer, a moment before its process is gone.
		if (game.state.code == code::GAME_ENDED && game.session.ended == 0) {
			await_end(game.session, interest);
			game.session.ended = remote::still_runs(game.session) ? 0 : now_s();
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
				ended += "\n" + ended_head(session) + (session.scene.empty() ? "" : " Scene " + session.scene + ".");
			}
			continue;
		}
		++running_count;
		running += "\n" + described(session, game.state);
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
	Reply reply;
	reply.head = (running_count == 0 ? "No running game" : count_text(static_cast<std::int64_t>(running_count), "running game", "running games")) +
			" with a Pitwall link in " + (finder_.project().name.empty() ? "this project" : finder_.project().name) + ".";
	if (wait_s > 0) {
		reply.head += " Waited " + std::to_string(waited_s) + " of " + std::to_string(wait_s) + " s.";
	}
	reply.body = running.empty() ? running : running.substr(1);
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

std::optional<Tools::Reached> Tools::reach(std::string_view id, ToolAnswer &problem) {
	std::optional<Session> session = finder_.pick(id, false, problem);
	if (!session.has_value()) {
		return std::nullopt;
	}
	GameReply refused;
	std::unique_ptr<GameLink> link = GameLink::open(*session, client_, {}, refused, allows_picture_);
	if (link == nullptr) {
		problem = refusal_of(refused);
		return std::nullopt;
	}
	return Reached{ std::move(*session), std::move(link) };
}

bool Tools::may_hold(const Session &session, ToolAnswer &problem) const {
	if (allows_hold_ || started_.find(session) != nullptr) {
		return true;
	}
	problem = refusal(remote::code::NOT_ALLOWED, "This server did not start " + session.id +
					", so the user may be playing it. Start your own game with session start. The user can allow this with --allow-hold.");
	return false;
}

ToolAnswer Tools::start(const JsonObject &arguments, const Interest &interest) {
	const Clock::time_point began = Clock::now();
	const auto left_ms = [began] {
		return MOST_WAIT_MS - std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began).count();
	};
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
	const StartedGames::Result result = started_.start(request, MOST_WAIT_MS, interest);
	if (!result.session.has_value()) {
		std::string text = result.problem;
		if (!result.output.empty()) {
			Session failed;
			failed.project = finder_.project().folder;
			text += "\nThe end of its output:\n" + redactor_for(failed).redact_each(log_file_entries(result.output)).text;
		}
		return refusal(code::START_FAILED, text);
	}
	const Session &session = *result.session;
	GameReply state;
	// The first scene may load for longer than one answer waits.
	if (const std::unique_ptr<GameLink> link = GameLink::open(session, client_, {}, state, false, left_ms(), &interest)) {
		do {
			state = link->ask("status", "{}", std::max<std::int64_t>(GameLink::ANSWER_MS, left_ms()), &interest);
		} while (state.is_good() && (text_field(state, "state") == "not_answering" || state.fields().flag("awaits_first_step").value_or(false)) &&
				left_ms() > 0 && interest.sleep(START_LOOK_MS));
	}
	if (state.code == code::GAME_ENDED) {
		return refusal(code::GAME_ENDED, session.id + " ended soon after its start. Read its logs.");
	}
	return pages_.first({ described(session, state) + (request.held ? hold_note(state) : std::string()) + (request.seed.has_value() ? seed_note(state, *request.seed) : std::string()) + view_note(state), {} }, Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::stop(std::string_view id, std::optional<std::int64_t> wait_s, const Interest &interest) {
	ToolAnswer problem;
	const std::optional<Session> session = finder_.pick(id, false, problem);
	if (!session.has_value() || !may_hold(*session, problem)) {
		return problem;
	}
	const std::shared_ptr<StartedGame> own = started_.find(*session);
	const Clock::time_point began = Clock::now();
	const std::int64_t wait_ms = std::max(quit_ms_, wait_s.value_or(0) * 1'000);
	const Clock::time_point waits_until = began + std::chrono::milliseconds(wait_ms);
	const auto waited = [began] {
		return duration_text(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - began).count());
	};
	GameReply asked;
	if (own != nullptr) {
		asked = own->ask_to_stop(wait_ms, interest);
	} else if (const std::unique_ptr<GameLink> link = GameLink::open(*session, client_, {}, asked, false, wait_ms, &interest)) {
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
		own->was_forced.store(true);
		end_process(session->process_id, session->process_start);
	}
	if (own != nullptr && own->was_forced.load() && how == "ended") {
		how = "was ended by force by another call";
	}
	std::string text = session->id + ": " + how;
	if (own != nullptr) {
		// The program that started the game ends just after it.
		const Clock::time_point ends_by = Clock::now() + std::chrono::milliseconds(quit_ms_);
		look_until(ends_by, QUIT_LOOK_MS, interest, [&] { return own->process->has_ended(); });
		if (!own->process->has_ended()) {
			own->was_starter_forced.store(true);
			own->process->end_all();
		}
		if (const std::optional<std::int64_t> exit_code = own->exit_code()) {
			text += ", exit code " + std::to_string(*exit_code);
		} else if (own->was_starter_forced.load() && !own->was_forced.load()) {
			text += ". Its exit code is not known, because the program that started it did not end and was ended by force";
		}
	}
	return pages_.first({ text + ". To read its logs, pass this id as `game`.", {} }, Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::control_time(const std::string &action, const JsonObject &arguments, const Interest &interest) {
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem);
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

ToolAnswer Tools::inspect(const JsonObject &arguments, const Interest &interest) {
	const auto most_characters = static_cast<std::size_t>(arguments.number("max_chars").value_or(Pages::DEFAULT_CHARACTERS));
	if (const auto cursor = arguments.text("cursor")) {
		return pages_.next(*cursor, most_characters);
	}
	if (arguments.text("view") == "screenshot") {
		return screenshot(arguments, interest);
	}
	const bool is_tree = arguments.text("view") == "tree";
	const std::string path(arguments.text("path").value_or(""));
	if (!is_tree && path.empty()) {
		return refusal(remote::code::BAD_VALUE, "`view` node needs a `path`. Use `view` tree to find one.");
	}
	const std::string find(arguments.text("find").value_or(""));
	const std::int64_t depth = arguments.number("depth").value_or(DEFAULT_DEPTH);
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	if (!path.empty()) {
		remote::add_text(draft, asked, "path", path);
	}
	if (!find.empty()) {
		remote::add_text(draft, asked, "find", find);
	} else if (is_tree) {
		yyjson_mut_obj_add_int(draft.get(), asked, "depth", depth);
	}
	yyjson_mut_val *properties = yyjson_mut_obj_add_arr(draft.get(), asked, "properties");
	for (const std::string_view name : arguments.texts("properties")) {
		yyjson_mut_arr_add_strn(draft.get(), properties, name.data(), name.size());
	}
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem);
	if (!game.has_value()) {
		return problem;
	}
	GameReply done = game->link->ask(is_tree ? "tree" : "node", remote::written(draft), MOST_WAIT_MS, &interest);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	Reply reply{ head_of(game->session, game->link->ask("status")), std::move(done.block) };
	if (is_tree) {
		const JsonObject fields = done.fields();
		const std::int64_t nodes = fields.number("nodes").value_or(0);
		const std::int64_t looked_at = fields.number("looked_at").value_or(0);
		const std::int64_t frames = fields.number("frames").value_or(1);
		reply.head += " " + count_text(nodes, "node", "nodes") + (find.empty() ? ", to depth " + std::to_string(depth) : " of " + std::to_string(looked_at) + " found") +
				(frames > 1 ? ", read over " + std::to_string(frames) + " frames" : std::string()) + ".";
		if (fields.flag("is_cut").value_or(false)) {
			reply.head += " The rest is left out. Give a `path` or `find`.";
		}
	}
	reply.head += redacted_note(done.redacted);
	return pages_.first(std::move(reply), most_characters);
}

ToolAnswer Tools::screenshot(const JsonObject &arguments, const Interest &interest) {
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem);
	if (!game.has_value()) {
		return problem;
	}
	const std::int64_t most_side = arguments.number("max_side").value_or(DEFAULT_SIDE);
	GameReply done = game->link->ask("picture", "{\"max_side\":" + std::to_string(most_side) + "}", MOST_WAIT_MS, &interest);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	const JsonObject fields = done.fields();
	const auto size = [&fields](const char *width, const char *height) {
		return std::to_string(fields.number(width).value_or(0)) + " x " + std::to_string(fields.number(height).value_or(0));
	};
	std::string head = head_of(game->session, game->link->ask("status")) + " Picture of " + size("width", "height") + " pixels, from " +
			size("view_width", "view_height") + ", as frame " + std::to_string(fields.number("frame").value_or(0)) + " was drawn.";
	if (const std::int64_t stopped_us = fields.number("stopped_us").value_or(0); stopped_us > 0) {
		head += " This renderer stopped the game for " + std::to_string((stopped_us + 999) / 1000) + " ms to take the picture.";
	}
	ToolAnswer answer = pages_.first({ std::move(head), {} }, Pages::DEFAULT_CHARACTERS);
	answer.picture = std::move(done.block);
	answer.picture_type = text_field(done, "type");
	return answer;
}

ToolAnswer Tools::watch(const JsonObject &arguments, const Interest &interest) {
	const auto most_characters = static_cast<std::size_t>(arguments.number("max_chars").value_or(Pages::DEFAULT_CHARACTERS));
	if (const auto cursor = arguments.text("cursor")) {
		return pages_.next(*cursor, most_characters);
	}
	const std::string action(arguments.text("action").value_or("read"));
	if (action == "compare") {
		return compare(arguments, interest);
	}
	const std::int64_t wait_ms = action == "stop" ? 0 : arguments.number("wait_s").value_or(DEFAULT_WATCH_S) * 1'000;
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem);
	if (!game.has_value()) {
		return problem;
	}
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	if (action == "start") {
		for (const char *name : { "values", "steps", "may_be_missing" }) {
			arguments.copy(name, draft, asked);
		}
		if (const GameReply started = game->link->ask("watch_start", remote::written(draft), GameLink::ANSWER_MS, &interest); !started.is_good()) {
			return refusal_of(started);
		}
		asked = remote::start_object(draft);
	} else {
		arguments.copy("from", draft, asked);
		arguments.copy("to", draft, asked);
	}
	yyjson_mut_obj_add_int(draft.get(), asked, "wait_ms", wait_ms);
	GameReply done = game->link->ask(action == "stop" ? "watch_stop" : "watch_read", remote::written(draft), wait_ms + WATCH_MARGIN_MS, &interest);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	Reply reply{ head_of(game->session, game->link->ask("status")) + watch_note(done.fields()), std::move(done.block) };
	if (done.fields().number("steps").value_or(0) == 0) {
		reply.body.clear();
	}
	reply.head += redacted_note(done.redacted);
	return pages_.first(std::move(reply), most_characters);
}

std::optional<remote::RecordedRun> Tools::last_run(Session &session, const Interest &interest, ToolAnswer &problem) const {
	if (session.ended == 0) {
		GameReply numbers;
		if (const std::unique_ptr<GameLink> link = GameLink::open(session, client_, {}, numbers)) {
			numbers = link->ask("watch_numbers", "{}", GameLink::ANSWER_MS, &interest);
		}
		if (numbers.is_good()) {
			std::optional<remote::RecordedRun> run = remote::unpacked_run(numbers.block);
			if (!run.has_value()) {
				problem = refusal(remote::code::BAD_VALUE, session.id + " gave a record that this server cannot read. The addon of the game may have another version.");
			}
			return run;
		}
		if (numbers.code != code::GAME_ENDED) {
			problem = refusal(numbers.code, session.id + ": " + numbers.text);
			return std::nullopt;
		}
		await_end(session, interest);
		session.ended = now_s();
	}
	std::optional<remote::RecordedRun> run = remote::kept_run(finder_.runs_folder(), session.id);
	if (!run.has_value()) {
		problem = refusal(remote::code::NOT_FOUND, session.id + " ended, and left no record that this server can read. It recorded nothing, or it crashed or was ended by force during its last record, or its addon has "
						"another version. Pitwall keeps records for a day, and removes the oldest above 64 MiB.");
	}
	return run;
}

ToolAnswer Tools::compare(const JsonObject &arguments, const Interest &interest) {
	const std::string_view with = arguments.text("with").value_or("");
	if (with.empty()) {
		return refusal(remote::code::BAD_VALUE, "`compare` needs the id of one game in `game` and of the other one in `with`.");
	}
	std::vector<NamedRun> runs;
	std::string ended;
	std::optional<logic::Redactor> redactor;
	for (const std::string_view id : { arguments.text("game").value_or(""), with }) {
		ToolAnswer problem;
		std::optional<Session> session = finder_.pick(id, true, problem);
		if (!session.has_value()) {
			return problem;
		}
		if (!runs.empty() && runs.front().id == session->id) {
			return refusal(remote::code::BAD_VALUE, "`game` and `with` are the same game. A game keeps only its last record, so a comparison needs two games.");
		}
		std::optional<remote::RecordedRun> run = last_run(*session, interest, problem);
		if (!run.has_value()) {
			return problem;
		}
		if (session->ended != 0) {
			ended += " " + session->id + " ended " + duration_text(now_s() - session->ended) + " ago. Its record is from its file.";
		}
		runs.push_back({ session->id, std::move(*run) });
		redactor = redactor.has_value() ? std::move(redactor) : redactor_for(*session);
	}
	const double tolerance = arguments.real("tolerance").value_or(DEFAULT_TOLERANCE);
	const RunComparison found = compare_runs(runs[0], runs[1], tolerance);
	if (!found.problem.empty()) {
		return refusal(remote::code::BAD_VALUE, redactor->redact(found.problem).text);
	}
	logic::Redaction body = redactor->redact(comparison_body(found, runs[0], runs[1]));
	Reply reply{ comparison_head(found, runs[0], runs[1], tolerance) + ended + redacted_note(static_cast<std::int64_t>(body.total())), std::move(body.text) };
	return pages_.first(std::move(reply), static_cast<std::size_t>(arguments.number("max_chars").value_or(Pages::DEFAULT_CHARACTERS)));
}

namespace {

/// The first entries that came into the game's log after the number `after`, for the end of an answer.
std::string new_logs(GameLink &link, std::int64_t after, std::int64_t &redacted) {
	const GameReply part = link.ask("logs", "{\"after\":" + std::to_string(after) + R"(,"kinds":["error","warning","output"],"most_bytes":)" + std::to_string(MOST_NEW_LOG_BYTES) + "}");
	if (!part.is_good()) {
		return {};
	}
	std::string text;
	std::size_t count = 0;
	add_entries(part.text, "", text, count);
	if (count == 0) {
		return "\nNothing new in the log.";
	}
	redacted += part.redacted;
	const std::int64_t next = part.fields().number("next").value_or(after);
	const std::int64_t lost = part.fields().number("lost").value_or(0);
	return "\nNew in the log:" + (lost == 0 ? "" : " " + count_text(lost, "older message is", "older messages are") + " gone.") + "\n" + text + (part.fields().flag("has_more").value_or(false) ? "\nThere is more: `logs` with `after` " + std::to_string(next) + " and the `kinds` that you need." : "");
}

} // namespace

ToolAnswer Tools::input(const JsonObject &arguments, const Interest &interest) {
	const Clock::time_point ends_by = Clock::now() + std::chrono::milliseconds(INPUT_MS);
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem);
	if (!game.has_value() || !may_hold(game->session, problem)) {
		return problem;
	}
	const std::int64_t last_log = game->link->ask("status").fields().number("last_log").value_or(0);
	remote::JsonDraft draft;
	arguments.copy("do", draft, remote::start_object(draft));
	// Without the interest: only a call that knows that the input began can end it.
	const GameReply begun = game->link->ask("input", remote::written(draft));
	if (!begun.is_good()) {
		return refusal_of(begun);
	}
	const std::string run = "{\"run\":" + std::to_string(begun.fields().number("run").value_or(0)) + "}";
	// The last good look, and what ended the looks.
	GameReply seen;
	GameReply last;
	GameReply state;
	Clock::time_point moved = Clock::now();
	const auto number = [&seen](const char *name) { return seen.fields().number(name).value_or(0); };
	const auto is_over = [&seen] { return seen.fields().flag("is_over").value_or(false); };
	const auto look = [&] {
		last = game->link->ask("input_read", run);
		if (!last.is_good()) {
			return true;
		}
		const std::int64_t steps = number("steps");
		seen = std::move(last);
		last = GameReply();
		if (number("steps") > steps) {
			moved = Clock::now();
		} else if (!is_over() && Clock::now() - moved > INPUT_SILENT) {
			state = game->link->ask("status");
			moved = Clock::now();
			return has_stopped(state);
		}
		return is_over();
	};
	look_until(ends_by, INPUT_LOOK_MS, interest, look);
	if (last.code == code::GAME_ENDED) {
		await_end(game->session, interest);
		Session ended = game->session;
		ended.ended = now_s();
		Reply reply{ ended_head(ended) + " It ended during the input. This is what it told last.", {} };
		reply.body = seen.block.empty() ? "What was sent is not known." : seen.block.substr(1);
		return pages_.first(std::move(reply), Pages::DEFAULT_CHARACTERS);
	}
	std::string why;
	if (!is_over()) {
		if (!last.is_good()) {
			return refusal_of(last);
		}
		if (has_stopped(state)) {
			why = " The game's main thread stopped during the input. If it goes on, the input goes on too, and then everything goes up.";
		} else {
			// It lets everything go up.
			const bool is_ended = game->link->ask("pause").is_good();
			look();
			why = is_ended ? " The input took too long and was ended. Nothing is held down now."
						   : " The input took too long, and the game did not answer the call to end it. The input goes on by itself, and then everything goes up.";
		}
	}
	if (!has_stopped(state)) {
		state = game->link->ask("status");
	}
	const std::int64_t inputs = number("inputs");
	const std::int64_t steps = number("steps");
	Reply reply{ head_of(game->session, state) + " " + (inputs == 0 ? "No input" : std::to_string(number("sent")) + " of " + count_text(inputs, "input", "inputs") + " sent") + (number("waits") == 0 ? "" : " and " + count_text(number("waits"), "wait", "waits")) + ", in " + count_text(steps, "physics step", "physics steps"), {} };
	reply.head += (steps == 0 ? std::string() : steps == 1 ? ", physics frame " + std::to_string(number("first_frame")) : ", physics frames " + std::to_string(number("first_frame")) + " to " + std::to_string(number("last_frame"))) + "." + why;
	reply.body = seen.block.empty() ? std::string() : seen.block.substr(1);
	std::int64_t redacted = seen.redacted;
	reply.body += new_logs(*game->link, last_log, redacted);
	reply.head += redacted_note(redacted);
	return pages_.first(std::move(reply), Pages::DEFAULT_CHARACTERS);
}

ToolAnswer Tools::logs(const JsonObject &arguments, const Interest &interest) {
	LogRequest request;
	request.most_characters = static_cast<std::size_t>(arguments.number("max_chars").value_or(Pages::DEFAULT_CHARACTERS));
	if (const auto cursor = arguments.text("cursor")) {
		return pages_.next(*cursor, request.most_characters);
	}
	request.kinds = arguments.texts("kinds");
	request.match = arguments.text("match").value_or("");
	request.after = arguments.number("after").value_or(0);
	request.wait_s = arguments.number("wait_s").value_or(0);
	ToolAnswer problem;
	std::optional<Session> session = finder_.pick(arguments.text("game").value_or(""), true, problem);
	if (!session.has_value()) {
		return problem;
	}
	std::string_view note;
	const Clock::time_point waits_until = Clock::now() + std::chrono::seconds(request.wait_s);
	if (session->ended == 0) {
		GameReply state;
		Found found;
		if (const std::unique_ptr<GameLink> link = GameLink::open(*session, client_, {}, state, false, request.wait_s * 1'000, &interest)) {
			state = read_running(*link, request, waits_until, interest, found);
			// The whole report of a crash is in the log file, once the game is gone.
			const Clock::time_point gone_by = std::max(waits_until, Clock::now() + std::chrono::milliseconds(quit_ms_));
			if (state.is_good()) {
				state = link->ask("status", "{}", patience_ms(waits_until), &interest);
			}
			while (state.is_good() && text_field(state, "state") == CRASHED && Clock::now() < gone_by && interest.sleep(QUIT_LOOK_MS)) {
				state = link->ask("status");
			}
		}
		if (state.is_good()) {
			Reply reply{ head_of(*session, state), std::move(found.text) };
			reply.head += " " + (found.entries == 0 ? none_found(request.kinds, !request.match.empty()) : count_text(static_cast<std::int64_t>(found.entries), "entry", "entries")) +
					(request.after > 0 ? " after #" + std::to_string(request.after) : "") + ", the last number is #" + std::to_string(found.last) + ".";
			if (found.lost > 0) {
				reply.head += " " + count_text(found.lost, "older message is", "older messages are") + " gone.";
			}
			reply.head += redacted_note(found.redacted);
			return pages_.first(std::move(reply), request.most_characters);
		}
		if (state.code != code::GAME_ENDED) {
			return refusal_of(state);
		}
		note = " It ended during this call.";
	}
	await_end(*session, interest);
	if (session->ended == 0) {
		session->ended = now_s();
	}
	return ended_logs(*session, request, note);
}

void Tools::await_end(const Session &session, const Interest &interest) const {
	const Clock::time_point gone_by = Clock::now() + std::chrono::milliseconds(quit_ms_);
	look_until(gone_by, QUIT_LOOK_MS, interest, [&] { return !remote::still_runs(session); });
	if (const std::shared_ptr<StartedGame> own = started_.find(session)) {
		const Clock::time_point ends_by = Clock::now() + std::chrono::milliseconds(quit_ms_);
		look_until(ends_by, QUIT_LOOK_MS, interest, [&] { return own->exit_code().has_value() || own->process->has_ended(); });
	}
}

GameReply Tools::read_running(GameLink &link, const LogRequest &request, Clock::time_point waits_until, const Interest &interest, Found &found) {
	std::string kinds;
	for (const std::string_view kind : request.kinds) {
		// The definition allows only words without a character that JSON would escape.
		kinds += (kinds.empty() ? "\"" : ",\"") + std::string(kind) + "\"";
	}
	found.last = request.after;
	GameReply part;
	look_until(waits_until, LOOK_MS, interest, [&] {
		for (bool has_more = true; has_more;) {
			part = link.ask("logs", "{\"after\":" + std::to_string(found.last) + ",\"kinds\":[" + kinds + "]}", patience_ms(waits_until), &interest);
			if (!part.is_good()) {
				return true;
			}
			const JsonObject fields = part.fields();
			add_entries(part.text, request.match, found.text, found.entries);
			found.last = fields.number("next").value_or(found.last);
			found.lost += fields.number("lost").value_or(0);
			found.redacted += part.redacted;
			has_more = fields.flag("has_more").value_or(false);
		}
		return found.entries > 0;
	});
	return part;
}

ToolAnswer Tools::ended_logs(const Session &session, const LogRequest &request, std::string_view note) {
	const std::optional<FileEnd> log = ended_log(session, started_.output_of(session));
	if (!log.has_value()) {
		return refusal(remote::code::NOT_FOUND, session.id + " ended, and no log file of it is left.");
	}
	remote::LogRing ring;
	const remote::LogFilter filter = remote::log_filter(request.kinds).value_or(remote::LogFilter());
	const std::int64_t redacted = read_log(log->text, filter, ring, redactor_for(session));
	const remote::LogPage page = ring.read(0, remote::LogRing::MOST_BYTES, remote::LogFilter{ true, true, true });
	std::string entries;
	std::size_t count = 0;
	add_entries(remote::log_entries(page).text, request.match, entries, count);
	Reply reply{ ended_head(session) + std::string(note), std::move(entries) };
	reply.head += " " + (count == 0 ? none_found(request.kinds, !request.match.empty()) : count_text(static_cast<std::int64_t>(count), "entry", "entries")) + " in its log file.";
	if (log->is_cut) {
		reply.head += " The start of the file is left out.";
	}
	if (!filter.takes(remote::LogKind::OUTPUT)) {
		// The file does not say which of its plain lines are errors, as the running game does.
		reply.head += " In this file, the text of printerr counts as \"output\".";
	}
	if (page.lost > 0) {
		reply.head += " " + count_text(page.lost, "older message is", "older messages are") + " left out.";
	}
	if (request.after > 0) {
		reply.head += " `after` has no effect here, because the log file has its own numbers.";
	}
	reply.head += redacted_note(redacted);
	return pages_.first(std::move(reply), request.most_characters);
}

logic::Redactor Tools::redactor_for(const Session &session) const {
	logic::RedactionInputs inputs = names_;
	inputs.project_dir = session.project;
	inputs.user_dir = session.user_folder;
	return logic::Redactor(inputs);
}

} // namespace gubbins::pitwall
