#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/logic/frame_state.h"

namespace gubbins {

/// One finding as an agent reads it. Times are seconds before now.
struct AgentFinding {
	/// How far the advice to rewrite its hot path is.
	enum class Rewrite : std::uint8_t {
		NONE, ///< No rewrite is advised for such a finding.
		GATHERING,
		READY,
		NOT_KNOWN, ///< `rewrite_reason` says why.
		NOT_WORTH_IT,
	};

	std::int64_t number = 0;
	std::string rule;
	std::string rule_version;
	std::string title;
	std::string severity;
	/// Its measured cost in a frame, or NAN.
	double cost_ms = 0.0;
	/// The rule finds something that takes no time of a frame.
	bool costs_no_time = false;
	double raised_s = 0.0;
	bool has_ended = false;
	double ended_s = 0.0;
	/// What shows that its cause is cured held after its end.
	bool is_verified = false;
	Rewrite rewrite = Rewrite::NONE;
	std::string rewrite_reason;
};

/// What the diagnosis of the running game knows now, and what it cannot know.
struct AgentFindings {
	/// A rule that watched for less time than it needs, and how much is left.
	struct TooEarly {
		std::string rule;
		double left_s = 0.0;
	};
	/// A rule whose trigger reads figures that have no value in this run.
	struct NoValue {
		std::string rule;
		std::vector<std::string> figures;
	};

	/// Whether it runs now. Else what follows is from before its end.
	bool runs = false;
	/// Whether the agent's time with it goes on. Without that, it can still run for somebody else.
	bool is_held_here = false;
	/// How long it has run, how long it goes on for the agent, and how long ago it stopped.
	double ran_s = 0.0;
	double left_s = 0.0;
	double stopped_s = 0.0;
	/// The part of that time in which the scene tree was paused, since the agent joined.
	double paused_s = 0.0;
	/// Somebody else holds it too, such as an open findings view, so it goes on after the agent's time.
	bool is_shared = false;
	/// What the start took of the main thread, where this request started it.
	std::int64_t start_us = 0;

	/// The standing findings, the costliest first, then the ended ones, the newest first.
	std::vector<AgentFinding> findings;
	std::int64_t ended_dropped = 0;

	/// The state of the frame, while it runs and reads the frames, and what holds the game to its cap.
	std::optional<logic::FrameReading> frame;
	std::string held_by;

	std::int64_t rules = 0;
	std::vector<TooEarly> too_early;
	std::vector<NoValue> no_value;
	std::vector<std::string> off;
	std::vector<std::string> not_here;
	/// The faults of rules that did not load.
	std::vector<std::string> problems;
	/// Whether the module that advises on rewrites runs.
	bool has_advisor = false;
};

enum class AgentPromptKind : std::uint8_t {
	TASK, ///< What "Copy prompt for an agent" gives.
	REWRITE, ///< What "Copy rewrite prompt" gives.
	VERDICT, ///< The form in which an agent tells whether the prompt was right.
};

/// A prompt that the main thread prepared.
struct AgentPrompt {
	struct Text {
		std::string text;
		std::int64_t redacted = 0;
		/// The parts that the size limit left out.
		std::vector<std::string> cut;
		bool is_cut_short = false;
	};

	AgentFinding finding;
	/// Writes the text. Any thread's, and it reads nothing of the engine. Empty where there is no prompt.
	std::function<Text()> write;
	/// The findings of the rule that was asked for, where there are several, or why there is no prompt.
	std::vector<std::int64_t> choices;
	std::string problem;
};

/// The findings of the running game as an agent reads them, which the guide module registers while it runs
/// (`set_agent_findings_source`), so the link needs neither that module nor the diagnosis. Nothing works before the
/// first call. The main thread's.
class AgentFindingsSource {
public:
	virtual ~AgentFindingsSource() = default;

	/// Reads what a start of the diagnosis needs, on other threads. False while that goes on: ask again in a later frame.
	/// Without it, the start reads those files on the main thread.
	virtual bool prepare_start() = 0;
	/// Lets the diagnosis run for `seconds` from now, and starts it where it does not run. 0 lets go of it.
	virtual void run_for(double seconds) = 0;
	/// The same, where it would end earlier than that.
	virtual void run_at_least(double seconds) = 0;
	/// The diagnosis runs until each `hold` had its `release`, whatever `run_for` says.
	virtual void hold() = 0;
	virtual void release() = 0;
	virtual AgentFindings read() = 0;
	/// The number of the newest finding of this run of the game, or 0 before the first.
	virtual std::int64_t newest_number() const = 0;
	/// Prepares a prompt of the finding that `which` names: a rule's id, or a finding's number.
	virtual AgentPrompt prompt(const std::string &which, AgentPromptKind kind) = 0;

protected:
	AgentFindingsSource() = default;
	AgentFindingsSource(const AgentFindingsSource &) = default;
	AgentFindingsSource &operator=(const AgentFindingsSource &) = default;
};

/// Registers the source (null while no module gives one).
void set_agent_findings_source(AgentFindingsSource *source);
AgentFindingsSource *agent_findings_source();

} // namespace gubbins
