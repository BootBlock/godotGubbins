#include "modules/remote/findings_calls.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/agent_findings.h"
#include "core/gubbins_info.h"
#include "core/gubbins_modules.h"
#include "core/text.h"
#include "modules/remote/fixed_time.h"
#include "modules/remote/logic/frame_text.h"
#include "modules/remote/logic/node_text.h"
#include "modules/remote/render_time.h"

namespace gubbins::remote {

namespace {

/// How long the diagnosis runs at least after a call that does not say it, and the most that a call can ask for.
constexpr double DEFAULT_RUN_S = 120.0;
constexpr std::int64_t MOST_RUN_S = 3'600;

constexpr const char *GUIDE = "guide";
constexpr const char *DIAGNOSE = "diagnose";
constexpr const char *ADVISOR = "advisor";

std::int64_t milliseconds(double seconds) {
	return static_cast<std::int64_t>(std::llround(seconds * 1'000.0));
}

std::string seconds_text(double seconds) {
	return std::to_string(static_cast<std::int64_t>(std::llround(seconds))) + " s";
}

/// Why the module `name` does not run.
std::string missing_module(const char *name) {
	if (!GubbinsModules::get_compiled().has(name)) {
		return std::string("The library of this game was built without the module `") + name + "`.";
	}
	const std::string blocker = utf8_of(GubbinsModules::get_blocked_by(name));
	return std::string("The module `") + name + "` is off in this project" +
			(blocker.empty() ? ": the Project Setting " + utf8_of(GubbinsModules::setting_of(name)) + " is false."
							 : ", because the module `" + blocker + "` does not run.");
}

/// The reason where nothing gives findings in this game.
Answer no_findings_here() {
	const char *missing = GubbinsModules::is_active(DIAGNOSE) ? GUIDE : DIAGNOSE;
	return Answer::refusal(code::NOT_FOUND, missing_module(missing) + " So there are no findings and no prompts here.");
}

std::string joined(const std::vector<std::string> &names) {
	std::string text;
	for (const std::string &name : names) {
		text += (text.empty() ? "" : ", ") + name;
	}
	return text;
}

std::string cost_text(const AgentFinding &finding) {
	if (finding.costs_no_time) {
		return "takes no time of a frame";
	}
	if (std::isnan(finding.cost_ms)) {
		return "cost not measured";
	}
	char text[48];
	std::snprintf(text, sizeof(text), "%.2f ms a frame", finding.cost_ms);
	return text;
}

std::string rewrite_text(const AgentFinding &finding) {
	switch (finding.rewrite) {
		case AgentFinding::Rewrite::GATHERING:
			return " Rewrite advice: still measured.";
		case AgentFinding::Rewrite::READY:
			return " Rewrite advice: ready.";
		case AgentFinding::Rewrite::NOT_KNOWN:
			// Where no time is lost, there is no slow code to look for.
			return finding.costs_no_time ? "" : " Rewrite advice: not known. " + finding.rewrite_reason;
		case AgentFinding::Rewrite::NOT_WORTH_IT:
			return " Rewrite advice: no change is worth it.";
		case AgentFinding::Rewrite::NONE:
			break;
	}
	return "";
}

std::string finding_line(const AgentFinding &finding) {
	return "\n#" + std::to_string(finding.number) + " " + finding.rule + " (" + finding.severity + ") " + marked_string(finding.title) + ": " + cost_text(finding) + ", raised " + seconds_text(finding.raised_s) + " ago" +
			(!finding.has_ended ? "." : ", ended " + seconds_text(finding.ended_s) + " ago, cure " + (finding.is_verified ? "verified." : "not verified.")) + rewrite_text(finding);
}

class FindingsWork : public Work {
public:
	/// The diagnosis then runs for `run_s`, or without that for `at_least_s` or longer.
	FindingsWork(std::optional<std::int64_t> run_s, double at_least_s) : run_s_(run_s), at_least_s_(at_least_s) {}

	Progress step() override {
		AgentFindingsSource *source = agent_findings_source();
		is_here_ = source != nullptr;
		if (!is_here_) {
			refusal_ = no_findings_here();
			return Progress::DONE;
		}
		const bool starts = run_s_.value_or(0) > 0 || (!run_s_.has_value() && at_least_s_ > 0.0);
		if (starts && !source->prepare_start()) {
			return Progress::NEXT_FRAME;
		}
		if (run_s_.has_value()) {
			source->run_for(static_cast<double>(*run_s_));
		} else if (at_least_s_ > 0.0) {
			source->run_at_least(at_least_s_);
		}
		told_ = source->read();
		std::set<std::string> missing;
		for (const AgentFindings::NoValue &rule : told_.no_value) {
			missing.insert(rule.figures.begin(), rule.figures.end());
		}
		no_render_time_ = why_no_render_time(std::vector<std::string>(missing.begin(), missing.end()));
		if (!told_.has_advisor) {
			no_advisor_ = missing_module(ADVISOR);
		}
		return Progress::DONE;
	}

	Answer answer() override {
		if (!is_here_) {
			return std::move(refusal_);
		}
		Answer answer;
		if (told_.frame.has_value()) {
			answer.long_text.add(frame_text(*told_.frame, told_.held_by));
		}
		std::int64_t standing = 0;
		for (const AgentFinding &finding : told_.findings) {
			standing += finding.has_ended ? 0 : 1;
			answer.long_text.add(finding_line(finding));
		}
		answer.fields = { { "standing", standing }, { "ended", static_cast<std::int64_t>(told_.findings.size()) - standing },
			{ "dropped", told_.ended_dropped }, { "runs", told_.runs }, { "is_held_here", told_.is_held_here }, { "is_shared", told_.is_shared },
			{ "ran_ms", milliseconds(told_.ran_s) }, { "left_ms", milliseconds(told_.left_s) }, { "stopped_ms", milliseconds(told_.stopped_s) },
			{ "paused_ms", milliseconds(told_.paused_s) }, { "start_us", told_.start_us }, { "rules", told_.rules },
			{ "early", static_cast<std::int64_t>(told_.too_early.size()) } };
		if (const auto frames = FixedTime::frames_a_second()) {
			answer.fields.emplace_back("fixed_frames", *frames);
		}
		add_gaps(answer.long_text);
		return answer;
	}

private:
	/// What the list cannot tell, and why.
	void add_gaps(logic::TextEntries &text) const {
		if (!told_.too_early.empty()) {
			std::string line = "\nThese rules need more time: ";
			for (const AgentFindings::TooEarly &early : told_.too_early) {
				line += (&early == &told_.too_early.front() ? "" : ", ") + early.rule + " (" + seconds_text(std::ceil(early.left_s)) + ")";
			}
			text.add(line + ".");
		}
		if (!told_.no_value.empty()) {
			std::string line = "\nThese rules read a figure that has no value in this run, so they can miss a problem: ";
			for (const AgentFindings::NoValue &rule : told_.no_value) {
				line += (&rule == &told_.no_value.front() ? "" : ", ") + rule.rule + " (" + joined(rule.figures) + ")";
			}
			text.add(line + ".");
			text.add(no_render_time_);
		}
		if (!told_.not_here.empty()) {
			text.add("\nThese rules do not apply to this renderer, platform or engine version: " + joined(told_.not_here) + ".");
		}
		if (!told_.off.empty()) {
			text.add("\nThese rules are off in this project: " + joined(told_.off) + ".");
		}
		for (const std::string &problem : told_.problems) {
			text.add("\nThis rule has a fault: " + marked_string(problem));
		}
		if (!told_.has_advisor) {
			text.add("\nThere is no rewrite advice. " + no_advisor_);
		}
	}

	const std::optional<std::int64_t> run_s_;
	const double at_least_s_;
	bool is_here_ = false;
	Answer refusal_;
	AgentFindings told_;
	std::string no_advisor_;
	std::string no_render_time_;
};

class PromptWork : public Work {
public:
	PromptWork(std::string which, AgentPromptKind kind) : which_(std::move(which)), kind_(kind) {}

	Progress step() override {
		AgentFindingsSource *source = agent_findings_source();
		if (source == nullptr) {
			refusal_ = no_findings_here();
			return Progress::DONE;
		}
		if (kind_ == AgentPromptKind::REWRITE && !GubbinsModules::is_active(ADVISOR)) {
			refusal_ = Answer::refusal(code::NOT_FOUND, missing_module(ADVISOR) + " So there is no rewrite advice here.");
			return Progress::DONE;
		}
		prompt_ = source->prompt(which_, kind_);
		version_ = utf8_of(GubbinsInfo::get_version());
		return Progress::DONE;
	}

	Answer answer() override {
		if (!refusal_.code.empty()) {
			return std::move(refusal_);
		}
		if (!prompt_.choices.empty()) {
			std::string numbers;
			for (const std::int64_t number : prompt_.choices) {
				numbers += (numbers.empty() ? "#" : ", #") + std::to_string(number);
			}
			return Answer::refusal(code::BAD_VALUE, "This rule has several findings that ended: " + numbers + ". Give one of these numbers as `finding`.");
		}
		if (!prompt_.write) {
			return Answer::refusal(code::NOT_FOUND, prompt_.problem + (prompt_.finding.number > 0 && kind_ == AgentPromptKind::REWRITE ? rewrite_text(prompt_.finding) : ""));
		}
		AgentPrompt::Text text = prompt_.write();
		Answer answer;
		answer.block = std::move(text.text);
		answer.redacted = text.redacted;
		answer.fields = { { "number", prompt_.finding.number }, { "rule", prompt_.finding.rule }, { "rule_version", prompt_.finding.rule_version },
			{ "has_ended", prompt_.finding.has_ended }, { "version", version_ }, { "cut", joined(text.cut) }, { "is_cut_short", text.is_cut_short } };
		return answer;
	}

private:
	const std::string which_;
	const AgentPromptKind kind_;
	Answer refusal_;
	AgentPrompt prompt_;
	std::string version_;
};

std::unique_ptr<Work> prompt_work(const JsonObject &arguments, AgentPromptKind kind, Answer &refusal) {
	const std::string which(arguments.text("finding").value_or(""));
	if (which.empty()) {
		refusal = Answer::refusal(code::BAD_VALUE, "Give `finding`: the id of a rule or the number of a finding, as the action `findings` lists them.");
		return nullptr;
	}
	return std::make_unique<PromptWork>(which, kind);
}

} // namespace

void add_findings_calls(std::vector<Call> &calls) {
	calls.push_back({ "findings", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
						 const std::optional<std::int64_t> run_s = arguments.number("run_s");
						 if (run_s.has_value() && (*run_s < 0 || *run_s > MOST_RUN_S)) {
							 refusal = Answer::refusal(code::BAD_VALUE, "`run_s` is from 0 to " + std::to_string(MOST_RUN_S) + ".");
							 return nullptr;
						 }
						 const bool only_reads = arguments.flag("only_read").value_or(false);
						 return std::make_unique<FindingsWork>(run_s, only_reads ? 0.0 : DEFAULT_RUN_S);
					 } });
	calls.push_back({ "prompt", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
						 const bool is_rewrite = arguments.flag("is_rewrite").value_or(false);
						 return prompt_work(arguments, is_rewrite ? AgentPromptKind::REWRITE : AgentPromptKind::TASK, refusal);
					 } });
	calls.push_back({ "verdict", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
						 return prompt_work(arguments, AgentPromptKind::VERDICT, refusal);
					 } });
}

} // namespace gubbins::remote
