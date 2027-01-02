#include "pitwall/tools.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "core/machine_names.h"
#include "modules/remote/logic/kept_runs.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/guides.h"
#include "pitwall/log_file.h"
#include "pitwall/run_comparison.h"
#include "pitwall/tool_support.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonObject;
using remote::Session;

/// How often a call looks how far its input came. The game's main thread takes no part in that. A game may end right after an input, and
/// what the call saw last is then all that it knows.
constexpr std::int64_t INPUT_LOOK_MS = 10;
/// After how long without a physics step a call asks whether the game hangs.
constexpr std::chrono::milliseconds INPUT_SILENT{ 1'000 };
/// The time in which inputs must end. The rest is for the answer.
constexpr std::int64_t INPUT_MS = 40'000;
/// How deep a tree is listed where the call does not say.
constexpr std::int64_t DEFAULT_DEPTH = 3;
/// The longest side of a picture where the call does not say.
constexpr std::int64_t DEFAULT_SIDE = 1'024;
/// How long `watch` waits for the end of a record, in seconds. The answer of the game may come a little after that.
constexpr std::int64_t DEFAULT_WATCH_S = 50;
constexpr std::int64_t WATCH_MARGIN_MS = 5'000;
/// How far apart two numbers with a fraction may be in `compare` where the call does not say.
constexpr double DEFAULT_TOLERANCE = 0.001;
/// The log that the answer to an input has with it: about so many bytes of messages, without their numbers.
constexpr std::int64_t MOST_NEW_LOG_BYTES = 600;

/// A random name, by which a game tells this program from another client.
std::string client_name() {
	remote::TokenBytes bytes{};
	remote::random_bytes(bytes);
	return remote::token_text(bytes).substr(0, 16);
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

} // namespace

Tools::Tools(Options options) :
		finder_(std::move(options.project), options.folder, options.read_only),
		client_(client_name()),
		held_links_(client_),
		kept_(client_, held_links_),
		started_(finder_, options.folder, client_, std::move(options.engine), [this](const Session &session, const Interest &interest) { kept_.begin_at_first_frame(session, interest); }),
		scripts_(finder_.project().folder),
		quit_ms_(options.quit_ms),
		rights_(options.rights),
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
	if (name == "figures") {
		return figures(arguments, interest);
	}
	if (name == "experiment") {
		return experiment(arguments, interest);
	}
	if (name == "performance") {
		return performance(arguments, interest);
	}
	return name == "inspect" ? inspect(arguments, interest) : session(arguments, interest);
}

std::optional<Tools::Reached> Tools::reach(std::string_view id, ToolAnswer &problem, const Interest &interest) {
	std::optional<Session> session = pick(id, false, problem);
	if (!session.has_value()) {
		return std::nullopt;
	}
	GameReply refused;
	std::unique_ptr<GameLink> link = GameLink::open(*session, client_, {}, refused, rights_);
	if (link == nullptr) {
		problem = refusal_of(refused);
		return std::nullopt;
	}
	begin_kept({ *session }, interest);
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
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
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
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
	if (!game.has_value()) {
		return problem;
	}
	const std::int64_t most_side = arguments.number("max_side").value_or(DEFAULT_SIDE);
	GameReply done = game->link->ask("picture", "{\"max_side\":" + std::to_string(most_side) + "}", MOST_WAIT_MS, &interest);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	const std::string frame = ", as frame " + std::to_string(done.fields().number("frame").value_or(0)) + " was drawn.";
	return picture_answer(head_of(game->session, game->link->ask("status")), frame, done);
}

ToolAnswer Tools::picture_answer(std::string head, const std::string &when, GameReply &done) {
	const JsonObject fields = done.fields();
	const auto size = [&fields](const char *width, const char *height) {
		return std::to_string(fields.number(width).value_or(0)) + " x " + std::to_string(fields.number(height).value_or(0));
	};
	head += " Picture of " + size("width", "height") + " pixels, from " + size("view_width", "view_height") + when;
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
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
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
		std::optional<Session> session = pick(id, true, problem);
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
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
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
	std::optional<Session> session = pick(arguments.text("game").value_or(""), true, problem);
	if (!session.has_value()) {
		return problem;
	}
	std::string_view note;
	const Clock::time_point waits_until = Clock::now() + std::chrono::seconds(request.wait_s);
	if (session->ended == 0) {
		GameReply state;
		Found found;
		if (const std::unique_ptr<GameLink> link = GameLink::open(*session, client_, {}, state, {}, request.wait_s * 1'000, &interest)) {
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
		look_until(ends_by, QUIT_LOOK_MS, interest, [&] { return own->exit_code().has_value() || own->has_ended(); });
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
