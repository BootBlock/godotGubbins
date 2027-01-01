#include "modules/remote/effects_work.h"

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/node.hpp>

#include "core/logic/secrets.h"
#include "core/text.h"
#include "core/visual_effects.h"
#include "modules/remote/change_places.h"
#include "modules/remote/experiment.h"
#include "modules/remote/experiment_answer.h"
#include "modules/remote/node_access.h"

namespace gubbins::remote {

namespace {

constexpr std::size_t MOST_ROWS = 16;
/// So many values of one effect are named in the answer.
constexpr std::size_t MOST_NAMED = 2;

/// A part of the project that the agent adds to the table: its own grass, its own water.
struct AskedRow {
	std::string name;
	std::string path;
	std::string property;
	AskedValue off;
};

/// The places and values that turn one row off, made anew for each candidate that holds them.
struct RowSource {
	std::vector<EffectSwitch> switches;
	const AskedRow *asked = nullptr;
};

/// Adds what turns `source` off to `candidate`, without a value that it has already.
std::string add_changes(Experiment::Candidate &candidate, const RowSource &source, std::set<std::string> &names) {
	std::string problem;
	if (source.asked != nullptr) {
		std::unique_ptr<VariantPlace> place = property_place(source.asked->path, source.asked->property, problem);
		if (place == nullptr) {
			return problem;
		}
		godot::Variant off = fitted_value(source.asked->off, place->read().value_or(godot::Variant()), problem);
		if (!problem.empty()) {
			return place->name() + ": " + problem;
		}
		if (names.insert(place->name()).second) {
			candidate.changes.emplace_back(std::move(place), std::move(off));
		}
		return {};
	}
	for (const EffectSwitch &one : source.switches) {
		if (names.insert(one.name).second) {
			candidate.changes.emplace_back(place_of(one), one.off);
		}
	}
	return {};
}

/// What a candidate changes, in one line.
std::string changes_line(const Experiment::Candidate &candidate) {
	std::string line = candidate.name + ": ";
	for (std::size_t index = 0; index < std::min(MOST_NAMED, candidate.changes.size()); ++index) {
		line += (index == 0 ? "" : ", ") + candidate.changes[index].first->name();
	}
	if (candidate.changes.size() > MOST_NAMED) {
		line += ", and " + std::to_string(candidate.changes.size() - MOST_NAMED) + " more";
	}
	return line;
}

class EffectsWork : public Work {
public:
	EffectsWork(std::set<std::string> ids, std::vector<AskedRow> rows, Experiment::Plan plan, bool allows_connected) :
			ids_(std::move(ids)), rows_(std::move(rows)), plan_(std::move(plan)), client_(plan_.client), allows_connected_(allows_connected) {}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			survey_.begin();
		}
		if (!survey_.step()) {
			return Progress::NEXT_FRAME;
		}
		problem_ = begin(survey_.take());
		told_ = Experiment::shared().told(client_);
		// The engine's objects go here, on its own thread.
		plan_.candidates.clear();
		return Progress::DONE;
	}

	Answer answer() override {
		return problem_.empty() ? told_answer(told_) : Answer::refusal(code::BAD_VALUE, problem_);
	}

private:
	/// Whether the agent asked for `reading`. It asks for every effect of a compositor by `compositor`.
	bool is_asked(const EffectReading &reading) const {
		return ids_.empty() || ids_.count(reading.id) != 0 || ids_.count(facts_of(reading.effect).id) != 0;
	}

	std::string begin(const std::vector<EffectReading> &readings) {
		Experiment::Candidate all{ "All of these together", {}, 0, {} };
		std::set<std::string> names_of_all;
		std::string off;
		const auto add = [&](std::string name, const RowSource &source, std::size_t settle_frames) {
			Experiment::Candidate candidate{ std::move(name), {}, settle_frames, {} };
			std::set<std::string> names;
			std::string problem = add_changes(candidate, source, names);
			if (problem.empty()) {
				candidate.changes_line = changes_line(candidate);
				plan_.candidates.push_back(std::move(candidate));
				problem = add_changes(all, source, names_of_all);
				all.settle_frames = std::max(all.settle_frames, settle_frames);
			}
			return problem;
		};
		for (const EffectReading &reading : readings) {
			if (!is_asked(reading)) {
				continue;
			}
			if (reading.effect == VisualEffect::SUBSURFACE_SCATTERING && ids_.empty() && !reading.switches.empty()) {
				plan_.left_out.push_back(reading.id + ": in use, but Godot tells nobody its quality. Name it in `effects` to measure it. It then ends with the quality of the project's settings.");
				continue;
			}
			if (reading.switches.empty()) {
				off += (off.empty() ? "" : ", ") + reading.id + (reading.note.empty() ? "" : " (" + reading.note + ")");
				continue;
			}
			if (std::string problem = add(reading.label + " (" + reading.id + ")", { reading.switches, nullptr }, facts_of(reading.effect).settle_frames); !problem.empty()) {
				return problem;
			}
		}
		for (const AskedRow &row : rows_) {
			if (std::string problem = add(row.name, { {}, &row }, logic::TurnMeter::STILL_FRAMES); !problem.empty()) {
				return problem;
			}
			const godot::Node *node = find_node(string_of(row.path));
			if (!allows_connected_ && (is_game_connected() || (node != nullptr && is_connected(node->get_multiplayer())))) {
				return CONNECTED_REFUSAL;
			}
		}
		if (!off.empty()) {
			plan_.left_out.push_back("Off, or not in use in this view: " + off + ".");
		}
		if (plan_.candidates.empty()) {
			std::string reason = "None of these effects can be measured.";
			for (const std::string &line : plan_.left_out) {
				reason += "\n" + line;
			}
			return reason;
		}
		if (plan_.candidates.size() > 1) {
			all.changes_line = count_line(all.name, all.changes.size());
			plan_.ends_with_all = true;
			plan_.candidates.push_back(std::move(all));
		}
		// A pause would stop the other players too.
		plan_.holds_still = plan_.holds_still && (allows_connected_ || !is_game_connected());
		return Experiment::shared().begin(std::move(plan_));
	}

	const std::set<std::string> ids_;
	const std::vector<AskedRow> rows_;
	Experiment::Plan plan_;
	const std::string client_;
	const bool allows_connected_;
	bool has_begun_ = false;
	EffectSurvey survey_;
	std::string problem_;
	ExperimentTold told_;
};

/// Every id that the agent can name.
std::string known_ids() {
	std::string ids;
	for (std::size_t index = 0; index < static_cast<std::size_t>(VisualEffect::COUNT); ++index) {
		ids += (index == 0 ? "" : ", ") + std::string(facts_of(static_cast<VisualEffect>(index)).id);
	}
	return ids;
}

/// Whether `id` names an effect, or a class of compositor effect.
bool is_known(const std::string &id) {
	const std::string of_compositor = facts_of(VisualEffect::COMPOSITOR).id + std::string(":");
	if (id.compare(0, of_compositor.size(), of_compositor) == 0) {
		return true;
	}
	for (std::size_t index = 0; index < static_cast<std::size_t>(VisualEffect::COUNT); ++index) {
		if (id == facts_of(static_cast<VisualEffect>(index)).id) {
			return true;
		}
	}
	return false;
}

} // namespace

std::unique_ptr<Work> effects_work(const JsonObject &arguments, Answer &refusal) {
	const auto refuse = [&refusal](std::string text) {
		refusal = Answer::refusal(code::BAD_VALUE, std::move(text));
		return nullptr;
	};
	std::set<std::string> ids;
	for (const std::string_view id : arguments.texts("effects")) {
		if (!is_known(std::string(id))) {
			return refuse("There is no effect " + std::string(id) + ". The effects are: " + known_ids() + ".");
		}
		ids.emplace(id);
	}
	std::vector<AskedRow> rows;
	for (const JsonObject &one : arguments.objects("rows")) {
		const auto text_of = [&one](const char *name) { return std::string(one.text(name).value_or("")); };
		AskedRow row{ text_of("name"), text_of("path"), text_of("property"), asked_value(one, "off") };
		if (row.name.empty() || row.path.empty() || row.property.empty()) {
			return refuse("Each of `rows` needs `name`, `path`, `property` and `off`, the value that turns it off.");
		}
		if (logic::has_secret_name(row.property)) {
			refusal = Answer::refusal(code::NOT_ALLOWED, "The name " + row.property + " says that its value is private, so it is not changed.");
			return nullptr;
		}
		rows.push_back(std::move(row));
	}
	if (rows.size() > MOST_ROWS) {
		return refuse("`rows` has at most " + std::to_string(MOST_ROWS) + " entries.");
	}
	Experiment::Plan plan;
	plan.client = std::string(arguments.text("client").value_or(""));
	plan.are_effects = true;
	plan.renews = arguments.flag("hold").value_or(false);
	plan.holds_still = arguments.flag("still").value_or(false);
	if (std::string problem = read_change_time(arguments, plan.time); !problem.empty()) {
		return refuse(std::move(problem));
	}
	return std::make_unique<EffectsWork>(std::move(ids), std::move(rows), std::move(plan), arguments.flag("allow_connected").value_or(false));
}

} // namespace gubbins::remote
