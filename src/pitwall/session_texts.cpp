#include "pitwall/session_texts.h"

#include <algorithm>
#include <string_view>

#include "pitwall/game_finder.h"
#include "pitwall/tool_support.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonObject;

/// A healthy game whose log is silent for less than this is not worth a word.
constexpr std::int64_t LONG_SILENCE_MS = 5'000;
/// The scripts, and the loops of each, that `status` names where something waits for the next frame.
constexpr std::size_t MOST_LOOP_LINES = 20;
constexpr std::size_t MOST_LOOPS_A_LINE = 8;

} // namespace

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

std::string view_note(const GameReply &state) {
	if (!state.is_good() || !state.fields().number("view_width").has_value()) {
		return {};
	}
	const JsonObject fields = state.fields();
	return "\n  No window. View: " + std::to_string(fields.number("view_width").value_or(0)) + " x " + std::to_string(fields.number("view_height").value_or(0)) + " pixels, " +
			(fields.flag("has_project_size").value_or(false) ? "the project's size." : "set by the game.");
}

std::string hold_note(const GameReply &state) {
	if (!state.is_good() || text_field(state, "state") == "paused") {
		return {};
	}
	return state.fields().flag("awaits_first_step").value_or(false) || text_field(state, "state") != "running"
			? "\n  Not paused yet: the game has not come to its first physics step. It stops there."
			: "\n  NOT PAUSED: the game ended the pause itself, or it runs without a SceneTree.";
}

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

std::string seed_note(const GameReply &state, std::int64_t seed) {
	if (!state.fields().flag("has_seed").value_or(false)) {
		return "\n  Seed: not known, because the game did not say that it has it.";
	}
	return "\n  Seed " + std::to_string(seed) + " for `randi`, `randf`, `shuffle` and `pick_random`. Still random: a RandomNumberGenerator without a seed of its own, "
			"what follows `randomize()`, " + (state.fields().number("fixed_frames").has_value() ? "and threads." : "threads, and real time in `_process`.");
}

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

} // namespace gubbins::pitwall
