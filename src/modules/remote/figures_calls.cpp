#include "modules/remote/figures_calls.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/agent_findings.h"
#include "core/figures/live_figures.h"
#include "core/text.h"
#include "modules/remote/live_watches.h"
#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/moment.h"
#include "modules/remote/logic/watch_plan.h"
#include "modules/remote/logic/watch_texts.h"
#include "modules/remote/picture_call.h"
#include "modules/remote/render_time.h"

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::int64_t DEFAULT_LAST_S = 2;
constexpr std::int64_t MOST_WAIT_S = 50;
constexpr std::size_t MOST_NAMES = 16;
/// After the first event of a wait, more often follow at once.
constexpr std::chrono::seconds GATHERS{ 2 };
/// The names that one group shows as examples, and a search at most.
constexpr std::size_t GROUP_EXAMPLES = 3;
constexpr std::size_t MOST_FOUND = 100;

void add_limits(Answer &answer, const WatchLimits &limits) {
	answer.fields.emplace_back("answer_chars", limits[WatchLimit::ANSWER_CHARACTERS]);
	answer.fields.emplace_back("span_chars", limits[WatchLimit::SPAN_CHARACTERS]);
}

std::string client_of(const JsonObject &arguments) {
	return std::string(arguments.text("client").value_or(""));
}

/// Lists the figures, in groups or those that a pattern finds.
class NamesWork : public Work {
public:
	NamesWork(std::string client, std::vector<std::string> patterns) : client_(std::move(client)), patterns_(std::move(patterns)) {}

	Progress step() override {
		for (const godot::String &id : LiveFigures::known_ids()) {
			if (patterns_.empty() || std::any_of(patterns_.begin(), patterns_.end(), [&id](const std::string &pattern) { return id.matchn(string_of(pattern)); })) {
				ids_.push_back(utf8_of(id));
			}
		}
		limits_ = LiveWatches::shared().limits_of(client_);
		return Progress::DONE;
	}

	Answer answer() override {
		Answer answer;
		answer.fields = { { "names", static_cast<std::int64_t>(ids_.size()) } };
		add_limits(answer, limits_);
		if (patterns_.empty()) {
			add_groups(answer.long_text);
			return answer;
		}
		for (std::size_t index = 0; index < std::min(ids_.size(), MOST_FOUND); ++index) {
			answer.long_text.add("\n" + ids_[index]);
		}
		if (ids_.size() > MOST_FOUND) {
			answer.long_text.add("\n" + std::to_string(ids_.size() - MOST_FOUND) + " more names fit. Use a longer part of a name.");
		}
		return answer;
	}

private:
	void add_groups(logic::TextEntries &text) const {
		std::map<std::string, std::vector<const std::string *>> groups;
		for (const std::string &id : ids_) {
			groups[id.substr(0, id.find_first_of("./"))].push_back(&id);
		}
		std::string singles;
		for (const auto &[root, members] : groups) {
			if (members.size() == 1) {
				singles += (singles.empty() ? "" : ", ") + *members.front();
				continue;
			}
			std::string line = "\n" + root + " (" + std::to_string(members.size()) + "): ";
			for (std::size_t index = 0; index < std::min(members.size(), GROUP_EXAMPLES); ++index) {
				line += (index == 0 ? "" : ", ") + *members[index];
			}
			text.add(line + (members.size() > GROUP_EXAMPLES ? " ..." : ""));
		}
		if (!singles.empty()) {
			text.add("\nSingle ones: " + singles);
		}
	}

	const std::string client_;
	const std::vector<std::string> patterns_;
	std::vector<std::string> ids_;
	WatchLimits limits_;
};

/// Reads figures over a while.
class ReadWork : public Work {
public:
	ReadWork(std::string client, std::vector<std::string> names, std::int64_t last_s) : client_(std::move(client)), names_(std::move(names)), last_s_(last_s) {}

	Progress step() override {
		LiveWatches &watches = LiveWatches::shared();
		if (!reading_.has_value()) {
			limits_ = watches.limits_of(client_);
			reading_ = watches.begin_reading(names_, last_s_ * 1'000'000, unknown_);
			return reading_.has_value() ? Progress::NEXT_FRAME : Progress::DONE;
		}
		std::optional<std::vector<LiveWatches::Read>> read = watches.end_reading(*reading_);
		if (!read.has_value()) {
			return Progress::NEXT_FRAME;
		}
		read_ = std::move(*read);
		no_render_time_ = why_no_render_time(names_);
		return Progress::DONE;
	}

	Answer answer() override {
		if (!unknown_.empty()) {
			std::string names;
			for (const std::string &name : unknown_) {
				names += (names.empty() ? "" : ", ") + name;
			}
			return Answer::refusal(code::NOT_FOUND, "No figure has this name: " + names + ". Use `figures` without `names` for the groups, or with a part of a name and *.");
		}
		Answer answer;
		add_limits(answer, limits_);
		for (LiveWatches::Read &one : read_) {
			FigureTold told{ std::move(one.column), one.now, {}, one.samples.seconds, one.samples.is_every_frame };
			told.summary = logic::summed_up(one.samples.values, one.higher_is_worse);
			answer.long_text.add(figure_line(told));
		}
		answer.long_text.add(no_render_time_);
		return answer;
	}

private:
	const std::string client_;
	const std::vector<std::string> names_;
	const std::int64_t last_s_;
	std::optional<std::int64_t> reading_;
	std::vector<std::string> unknown_;
	std::vector<LiveWatches::Read> read_;
	std::string no_render_time_;
	WatchLimits limits_;
};

class BeginWatchWork : public Work {
public:
	BeginWatchWork(std::string client, WatchPlan plan) : client_(std::move(client)), plan_(std::move(plan)), name_(plan_.name), on_(plan_.on), reads_each_frame_(plan_.reads_each_frame()), run_s_(plan_.run_s), is_whole_run_(plan_.is_whole_run) {}

	Progress step() override {
		if (AgentFindingsSource *source = agent_findings_source(); on_ == WatchOn::FINDING && source != nullptr) {
			if (!source->prepare_start()) {
				return Progress::NEXT_FRAME;
			}
		}
		no_render_time_ = why_no_render_time(plan_.columns);
		LiveWatches &watches = LiveWatches::shared();
		problem_ = watches.begin(client_, std::move(plan_));
		key_ = watches.key_of(client_, name_);
		limits_ = watches.limits_of(client_);
		return Progress::DONE;
	}

	Answer answer() override {
		if (!problem_.empty()) {
			return Answer::refusal(code::BAD_VALUE, problem_);
		}
		Answer answer;
		answer.fields = { { "run_s", run_s_ }, { "reads_each_frame", reads_each_frame_ }, { "whole_run", is_whole_run_ } };
		if (!key_.empty()) {
			answer.fields.emplace_back("key", key_);
		}
		add_limits(answer, limits_);
		answer.long_text.add(no_render_time_);
		return answer;
	}

private:
	const std::string client_;
	WatchPlan plan_;
	const std::string name_;
	const WatchOn on_;
	const bool reads_each_frame_;
	const std::int64_t run_s_;
	const bool is_whole_run_;
	std::string problem_;
	/// The key that the person presses, for a watch on them.
	std::string key_;
	std::string no_render_time_;
	WatchLimits limits_;
};

class EndWatchWork : public Work {
public:
	EndWatchWork(std::string client, std::string name) : client_(std::move(client)), name_(std::move(name)) {}

	Progress step() override {
		ended_ = static_cast<std::int64_t>(LiveWatches::shared().end(client_, name_));
		limits_ = LiveWatches::shared().limits_of(client_);
		return Progress::DONE;
	}
	Answer answer() override {
		if (ended_ == 0) {
			return Answer::refusal(code::NOT_FOUND, name_.empty() ? "You have no watch that runs." : "You have no watch " + name_ + " that runs.");
		}
		Answer answer;
		answer.fields = { { "ended", ended_ } };
		add_limits(answer, limits_);
		return answer;
	}

private:
	const std::string client_;
	const std::string name_;
	std::int64_t ended_ = 0;
	WatchLimits limits_;
};

/// Tells what the watches saw, or first waits for an event.
class EventsWork : public Work {
public:
	EventsWork(const LogRing &ring, std::string client, std::string name, std::int64_t number, std::int64_t wait_s, bool only_counts) :
			ring_(ring), client_(std::move(client)), name_(std::move(name)), number_(number), only_counts_(only_counts), until_(Clock::now() + std::chrono::seconds(wait_s)) {}

	Progress step() override {
		const LiveWatches &watches = LiveWatches::shared();
		const Clock::time_point now = Clock::now();
		if (!has_news_ && watches.has_news(client_, name_)) {
			has_news_ = true;
			until_ = std::min(until_, now + GATHERS);
		}
		if (number_ == 0 && now < until_ && (has_news_ || watches.has_running(client_, name_))) {
			return Progress::NEXT_FRAME;
		}
		told_ = LiveWatches::shared().told(client_, name_, number_, !only_counts_);
		moment_ = number_ == 0 ? std::nullopt : LiveWatches::shared().around(client_, number_);
		return Progress::DONE;
	}

	Answer answer() override {
		if (told_.watches.empty()) {
			return Answer::refusal(code::NOT_FOUND, name_.empty() ? "You have no watch on this game. Begin one with `watch`." : "You have no watch " + name_ + ".");
		}
		Answer answer;
		std::int64_t running = 0;
		for (const WatchTold &watch : told_.watches) {
			running += watch.end == WatchEnd::RUNS ? 1 : 0;
		}
		answer.fields = { { "running", running } };
		add_limits(answer, told_.limits);
		if (number_ == 0) {
			answer.fields.push_back({ "fresh", static_cast<std::int64_t>(told_.fresh.size()) + told_.more_fresh });
			if (only_counts_) {
				return answer;
			}
			answer.long_text = board_text(told_);
			return answer;
		}
		const auto event = std::find_if(told_.events.begin(), told_.events.end(), [this](const WatchEvent &one) { return one.number == number_ && std::any_of(told_.watches.begin(), told_.watches.end(), [&one](const WatchTold &watch) { return watch.id == one.watch; }); });
		if (event == told_.events.end()) {
			return Answer::refusal(code::NOT_FOUND, "There is no event " + std::to_string(number_) + " here. It never came, or it went because the memory was full.");
		}
		answer.long_text = event_text(told_, *event);
		if (moment_.has_value()) {
			answer.long_text.add(moment_text(*moment_, ring_, event->began_usec, "its begin"));
		}
		return answer;
	}

private:
	const LogRing &ring_;
	const std::string client_;
	const std::string name_;
	const std::int64_t number_;
	/// There is no room for the events, so they stay new.
	const bool only_counts_;
	Clock::time_point until_;
	bool has_news_ = false;
	BoardTold told_;
	/// What came around the event that is asked for.
	std::optional<MomentTold> moment_;
};

/// Gives the picture of an event.
class EventPictureWork : public Work {
public:
	EventPictureWork(std::string client, std::int64_t number) : client_(std::move(client)), number_(number) {}

	Progress step() override {
		picture_ = LiveWatches::shared().picture_of(client_, number_);
		return Progress::DONE;
	}
	Answer answer() override {
		if (picture_.state == EventPicture::State::HERE) {
			return answer_of(*picture_.file, {});
		}
		const std::string why = picture_text(picture_);
		return Answer::refusal(code::NO_PICTURE, why.empty() ? "There is no event " + std::to_string(number_) + " with a picture here. Only a press of the user, in a watch `on` person, has one." : why);
	}

private:
	const std::string client_;
	const std::int64_t number_;
	EventPicture picture_;
};

/// Tells of the last 30 s, without an event.
class BeforeWork : public Work {
public:
	BeforeWork(const LogRing &ring, std::string client, std::string name) : ring_(ring), client_(std::move(client)), name_(std::move(name)) {}

	Progress step() override {
		LiveWatches &watches = LiveWatches::shared();
		told_ = watches.before(client_, name_, problem_);
		limits_ = watches.limits_of(client_);
		return Progress::DONE;
	}

	Answer answer() override {
		if (!told_.has_value()) {
			return Answer::refusal(code::NOT_FOUND, problem_);
		}
		Answer answer;
		add_limits(answer, limits_);
		answer.long_text = before_text(*told_, ring_);
		return answer;
	}

private:
	const LogRing &ring_;
	const std::string client_;
	const std::string name_;
	std::optional<MomentTold> told_;
	std::string problem_;
	WatchLimits limits_;
};

class LimitsWork : public Work {
public:
	LimitsWork(std::string client, std::vector<std::pair<WatchLimit, std::int64_t>> wanted) : client_(std::move(client)), wanted_(std::move(wanted)) {}

	Progress step() override {
		problem_ = LiveWatches::shared().set_limits(client_, wanted_);
		limits_ = LiveWatches::shared().limits_of(client_);
		return Progress::DONE;
	}
	Answer answer() override {
		if (!problem_.empty()) {
			return Answer::refusal(code::BAD_VALUE, problem_);
		}
		Answer answer;
		add_limits(answer, limits_);
		answer.long_text.add(limits_text(limits_));
		return answer;
	}

private:
	const std::string client_;
	const std::vector<std::pair<WatchLimit, std::int64_t>> wanted_;
	std::string problem_;
	WatchLimits limits_;
};

std::unique_ptr<Work> figures_work(const JsonObject &arguments, Answer &refusal) {
	std::vector<std::string> names;
	bool is_search = false;
	for (const std::string_view name : arguments.texts("names")) {
		names.emplace_back(name);
		is_search = is_search || name.find('*') != std::string_view::npos;
	}
	if (names.size() > MOST_NAMES) {
		refusal = Answer::refusal(code::BAD_VALUE, "`names` has at most " + std::to_string(MOST_NAMES) + " figures.");
		return nullptr;
	}
	if (names.empty() || is_search) {
		return std::make_unique<NamesWork>(client_of(arguments), std::move(names));
	}
	const std::int64_t last_s = arguments.number("last_s").value_or(DEFAULT_LAST_S);
	if (last_s < 1 || last_s > WatchLimits::MOST_LAST_S) {
		refusal = Answer::refusal(code::BAD_VALUE, "`last_s` is from 1 to " + std::to_string(WatchLimits::MOST_LAST_S) + ".");
		return nullptr;
	}
	return std::make_unique<ReadWork>(client_of(arguments), std::move(names), last_s);
}

std::unique_ptr<Work> begin_watch_work(const JsonObject &arguments, Answer &refusal) {
	std::string problem;
	std::optional<WatchPlan> plan = watch_plan(arguments, problem);
	if (!plan.has_value()) {
		refusal = Answer::refusal(code::BAD_VALUE, std::move(problem));
		return nullptr;
	}
	return std::make_unique<BeginWatchWork>(client_of(arguments), std::move(*plan));
}

std::unique_ptr<Work> limits_work(const JsonObject &arguments, Answer &refusal) {
	std::vector<std::pair<WatchLimit, std::int64_t>> wanted;
	const JsonObject set = arguments.object("set");
	for (const std::string_view asked : set.names()) {
		const std::string name(asked);
		const WatchLimit limit = WatchLimits::named(name);
		const std::optional<std::int64_t> value = set.number(name.c_str());
		if (limit == WatchLimit::COUNT || !value.has_value()) {
			refusal = Answer::refusal(code::BAD_VALUE, limit == WatchLimit::COUNT ? "There is no limit " + name + ". The action `limits` without `set` lists them." : "`" + name + "` is a whole number.");
			return nullptr;
		}
		wanted.emplace_back(limit, *value);
	}
	return std::make_unique<LimitsWork>(client_of(arguments), std::move(wanted));
}

} // namespace

void add_figures_calls(std::vector<Call> &calls, const LogRing &ring) {
	calls.push_back({ "figures", nullptr, &figures_work });
	calls.push_back({ "watch_on", nullptr, &begin_watch_work });
	calls.push_back({ "watch_off", nullptr, [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 return std::make_unique<EndWatchWork>(client_of(arguments), std::string(arguments.text("name").value_or("")));
					 } });
	calls.push_back({ "watch_events", nullptr, [&ring](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 return std::make_unique<EventsWork>(ring, client_of(arguments), std::string(arguments.text("name").value_or("")), std::max<std::int64_t>(arguments.number("number").value_or(0), 0),
								 std::clamp(arguments.number("wait_s").value_or(0), std::int64_t{ 0 }, MOST_WAIT_S), arguments.flag("only_counts").value_or(false));
					 } });
	calls.push_back({ "watch_picture", nullptr, [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 return std::make_unique<EventPictureWork>(client_of(arguments), arguments.number("number").value_or(0));
					 },
			false, &Rights::picture });
	calls.push_back({ "watch_before", nullptr, [&ring](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 return std::make_unique<BeforeWork>(ring, client_of(arguments), std::string(arguments.text("name").value_or("")));
					 } });
	calls.push_back({ "watch_limits", nullptr, &limits_work });
}

} // namespace gubbins::remote
