// The tool `performance`: what the rules of Redline found in the running game, and the text that they give for it.

#include "pitwall/tools.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include "pitwall/session_texts.h"
#include "pitwall/tool_support.h"

namespace gubbins::pitwall {

namespace {

using remote::JsonObject;

/// How long a call that begins the diagnosis waits where it does not say it: most rules answer after a few seconds.
constexpr std::int64_t DEFAULT_WAIT_S = 10;
/// A prompt has at most 12,000 characters where the project sets no other limit, so it comes in one piece.
constexpr std::int64_t PROMPT_CHARACTERS = 16'000;

std::string seconds_text(std::int64_t milliseconds) {
	return std::to_string((milliseconds + 500) / 1'000) + " s";
}

/// What the first line calls the text that `action` gives.
std::string_view text_name(std::string_view action) {
	return action == "verdict" ? "form for your verdict on the advice" : action == "rewrite" ? "rewrite prompt" : "prompt";
}

/// What the first line says of the diagnosis and its findings.
std::string findings_note(const JsonObject &fields, std::int64_t start_us) {
	const auto number = [&fields](const char *name) { return fields.number(name).value_or(0); };
	const std::int64_t standing = number("standing");
	const std::int64_t ended = number("ended");
	std::string note = standing == 0 ? " No finding stands" : " " + count_text(standing, "finding stands", "findings stand");
	note += ended == 0 ? "" : ", " + std::to_string(ended) + " ended";
	note += number("dropped") == 0 ? "." : ", and " + std::to_string(number("dropped")) + " older ones are no longer kept.";
	if (fields.flag("runs").value_or(false)) {
		note += " The diagnosis began " + seconds_text(number("ran_ms")) + " ago";
		if (!fields.flag("is_held_here").value_or(false)) {
			note += ". Your time with it is over, but it goes on, because the game also uses it.";
		} else {
			note += " and stops in " + seconds_text(number("left_ms"));
			note += fields.flag("is_shared").value_or(false) ? ", or later, because the game also uses it." : ". `run_s` changes that.";
		}
	} else {
		note += number("ran_ms") == 0 ? std::string(" The diagnosis did not run.")
									  : " The diagnosis ran for " + seconds_text(number("ran_ms")) + " and stopped " + seconds_text(number("stopped_ms")) + " ago.";
	}
	if (start_us > 0) {
		note += " Its start took " + std::to_string((start_us + 999) / 1'000) + " ms of the game's main thread.";
	}
	if (const std::int64_t paused = number("paused_ms"); paused > 0) {
		note += " The game was paused for " + seconds_text(paused) + " of that time, and a paused game does less work.";
	}
	if (const auto frames = fields.number("fixed_frames")) {
		note += " The game has fixed time (" + std::to_string(*frames) + " frames a second), so its frame rate is not the real one.";
	}
	if (standing + ended > 0) {
		note += " For the text of one, use the action `prompt` or `rewrite` with its number as `finding`.";
	} else if (number("early") > 0) {
		note += " Some rules need more time: call again with `wait_s`.";
	}
	return note;
}

} // namespace

ToolAnswer Tools::performance(const JsonObject &arguments, const Interest &interest) {
	const std::string action(arguments.text("action").value_or(""));
	const bool lists = action == "findings";
	const auto most_characters = static_cast<std::size_t>(
			arguments.number("max_chars").value_or(lists ? static_cast<std::int64_t>(Pages::DEFAULT_CHARACTERS) : PROMPT_CHARACTERS));
	if (const auto cursor = arguments.text("cursor")) {
		return pages_.next(*cursor, most_characters);
	}
	ToolAnswer problem;
	const std::optional<Reached> game = reach(arguments.text("game").value_or(""), problem, interest);
	if (!game.has_value()) {
		return problem;
	}
	return lists ? findings(*game, arguments, interest, most_characters) : prompt(*game, arguments, interest, most_characters);
}

ToolAnswer Tools::findings(const Reached &game, const JsonObject &arguments, const Interest &interest, std::size_t most_characters) {
	remote::JsonDraft draft;
	arguments.copy("run_s", draft, remote::start_object(draft));
	GameReply done = game.link->ask("findings", remote::written(draft), GameLink::ANSWER_MS, &interest);
	const std::int64_t start_us = done.is_good() ? done.fields().number("start_us").value_or(0) : 0;
	const std::int64_t wait_s = arguments.number("wait_s").value_or(start_us > 0 ? DEFAULT_WAIT_S : 0);
	if (done.is_good() && done.fields().flag("runs").value_or(false) && wait_s > 0) {
		const Clock::time_point until = Clock::now() + std::chrono::seconds(wait_s);
		look_until(until, LOOK_MS, interest, [&] { return !remote::still_runs(game.session); });
		// The first call set the time that the diagnosis runs, and this one must not add to it.
		done = game.link->ask("findings", R"({"only_read":true})", GameLink::ANSWER_MS, &interest);
	}
	if (!done.is_good()) {
		return refusal_of(done);
	}
	Reply reply{ head_of(game.session, game.link->ask("status")) + findings_note(done.fields(), start_us) + redacted_note(done.redacted), std::move(done.block) };
	reply.body.erase(0, reply.body.starts_with('\n') ? 1 : 0);
	return pages_.first(std::move(reply), most_characters);
}

ToolAnswer Tools::prompt(const Reached &game, const JsonObject &arguments, const Interest &interest, std::size_t most_characters) {
	const std::string action(arguments.text("action").value_or(""));
	const bool is_verdict = action == "verdict";
	remote::JsonDraft draft;
	yyjson_mut_val *asked = remote::start_object(draft);
	arguments.copy("finding", draft, asked);
	if (!is_verdict) {
		yyjson_mut_obj_add_bool(draft.get(), asked, "is_rewrite", action == "rewrite");
	}
	GameReply done = game.link->ask(is_verdict ? "verdict" : "prompt", remote::written(draft), GameLink::ANSWER_MS, &interest);
	if (!done.is_good()) {
		return refusal_of(done);
	}
	const JsonObject fields = done.fields();
	std::string head = game.session.id + ": the " + std::string(text_name(action)) + " of finding #" + std::to_string(fields.number("number").value_or(0)) + ", which " +
			(fields.flag("has_ended").value_or(false) ? "ended" : "stands") + ". Rule " + text_field(done, "rule") + ", version " + text_field(done, "rule_version") + ". godotGubbins " + text_field(done, "version") + ".";
	if (const std::string cut = text_field(done, "cut"); !cut.empty()) {
		head += " Left out by the size limit of the project: " + cut + ".";
	}
	if (fields.flag("is_cut_short").value_or(false)) {
		head += " Its end is left out too.";
	}
	head += redacted_note(done.redacted) +
			(is_verdict ? " Fill it in after your fix. Nothing was sent." : " The text is a suggestion: measure before you change something.");
	return pages_.first({ std::move(head), std::move(done.block) }, most_characters);
}

} // namespace gubbins::pitwall
