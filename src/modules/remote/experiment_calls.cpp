#include "modules/remote/experiment_calls.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <godot_cpp/classes/multiplayer_api.hpp>
#include <godot_cpp/classes/multiplayer_peer.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/offline_multiplayer_peer.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>

#include "core/logic/secrets.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/change_places.h"
#include "modules/remote/experiment.h"
#include "modules/remote/node_access.h"
#include "modules/remote/value_text.h"

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t MOST_CHANGES = 16;
constexpr std::int64_t MOST_WAIT_S = 50;
constexpr std::int64_t DEFAULT_KEEP_S = 30;

/// A change as the agent asks for it: of a property of a node, or of a global shader parameter.
struct Asked {
	std::string path;
	std::string property;
	std::string global;
	AskedValue value;
	AskedValue back;
};

Answer told_answer(const ExperimentTold &told) {
	Answer answer;
	answer.fields = { { "is_running", told.state == ExperimentState::KEEPS || told.state == ExperimentState::MEASURES }, { "left_s", told.left_s } };
	answer.long_text = experiment_text(told);
	return answer;
}

/// Whether `api` has other computers at its end.
bool is_connected(const godot::Ref<godot::MultiplayerAPI> &api) {
	if (api.is_null() || !api->has_multiplayer_peer()) {
		return false;
	}
	const godot::Ref<godot::MultiplayerPeer> peer = api->get_multiplayer_peer();
	return peer.is_valid() && godot::Object::cast_to<godot::OfflineMultiplayerPeer>(peer.ptr()) == nullptr &&
			peer->get_connection_status() != godot::MultiplayerPeer::CONNECTION_DISCONNECTED;
}

/// The files that the values name, loaded on the engine's own threads, so that the change stops the game for none.
class FilesAhead {
public:
	void ask_for(const std::string &path) {
		if (!names_resource(path)) {
			return;
		}
		godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
		const godot::String file = string_of(path);
		if (loader->exists(file) && loader->load_threaded_request(file) == godot::OK) {
			waits_.push_back(file);
		}
	}
	/// Whether each is there, or never will be.
	bool is_ready() {
		godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
		while (!waits_.empty() && loader->load_threaded_get_status(waits_.back()) != godot::ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
			// Kept, so that the engine has it in its cache as the change asks for it.
			loaded_.push_back(loader->load_threaded_get(waits_.back()));
			waits_.pop_back();
		}
		return waits_.empty();
	}

private:
	std::vector<godot::String> waits_;
	std::vector<godot::Ref<godot::Resource>> loaded_;
};

class BeginWork : public Work {
public:
	BeginWork(std::vector<Asked> asked, Experiment::Plan plan, bool allows_connected) : asked_(std::move(asked)), plan_(std::move(plan)), client_(plan_.client), allows_connected_(allows_connected) {}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			files_ = std::make_unique<FilesAhead>();
			for (const Asked &one : asked_) {
				if (const std::string *text = std::get_if<std::string>(&one.value)) {
					files_->ask_for(*text);
				}
			}
		}
		if (!files_->is_ready()) {
			return Progress::NEXT_FRAME;
		}
		problem_ = begin();
		told_ = Experiment::shared().told(client_);
		// The engine's objects go here, on its own thread.
		files_.reset();
		plan_.candidates.clear();
		return Progress::DONE;
	}

	Answer answer() override {
		if (!problem_.empty()) {
			return Answer::refusal(code::BAD_VALUE, problem_);
		}
		Answer answer = told_answer(told_);
		for (const std::string &warning : warnings_) {
			answer.long_text.add("\n" + warning);
		}
		return answer;
	}

private:
	std::string begin() {
		std::string problem;
		Experiment::Candidate candidate;
		std::set<std::string> names;
		candidate.name = asked_.size() == 1 ? "the change" : "the changes together";
		const godot::SceneTree *tree = running_tree();
		bool is_shared = tree != nullptr && is_connected(tree->get_multiplayer());
		for (const Asked &one : asked_) {
			std::unique_ptr<VariantPlace> place = one.global.empty() ? property_place(one.path, one.property, problem) : global_place(one, problem);
			if (place == nullptr) {
				return problem;
			}
			if (const godot::Node *node = one.global.empty() ? find_node(string_of(one.path)) : nullptr) {
				is_shared = is_shared || is_connected(node->get_multiplayer());
			}
			godot::Variant wanted = fitted_value(one.value, place->read().value_or(godot::Variant()), problem);
			if (!problem.empty()) {
				return place->name() + ": " + problem;
			}
			if (!names.insert(place->name()).second) {
				return "Two of the changes name " + place->name() + ".";
			}
			candidate.changes.emplace_back(std::move(place), std::move(wanted));
		}
		if (is_shared && !allows_connected_) {
			return "This game is connected to other computers, and a changed value may go to them. Ask the user. With their consent, give `allow_connected`.";
		}
		plan_.candidates.push_back(std::move(candidate));
		return Experiment::shared().begin(std::move(plan_));
	}

	std::unique_ptr<VariantPlace> global_place(const Asked &one, std::string &problem) {
		GlobalParameter parameter = global_parameter(one.global, one.back, problem);
		if (parameter.place != nullptr && parameter.differs_from_start) {
			warnings_.push_back("`back` of " + one.global + " is not the value that the project's settings give it at the start: " + value_text(parameter.start) +
					". Be sure that the game set it, because nobody can read it.");
		}
		return std::move(parameter.place);
	}

	const std::vector<Asked> asked_;
	Experiment::Plan plan_;
	const std::string client_;
	const bool allows_connected_;
	bool has_begun_ = false;
	std::unique_ptr<FilesAhead> files_;
	std::string problem_;
	std::vector<std::string> warnings_;
	ExperimentTold told_;
};

/// Tells how the experiment stands, or first waits for its end.
class StatusOfExperimentWork : public Work {
public:
	StatusOfExperimentWork(std::string client, std::int64_t wait_s) : client_(std::move(client)), until_(Clock::now() + std::chrono::seconds(wait_s)) {}

	Progress step() override {
		const Experiment &experiment = Experiment::shared();
		if (experiment.is_running() && Clock::now() < until_) {
			return Progress::NEXT_FRAME;
		}
		told_ = experiment.told(client_);
		return Progress::DONE;
	}
	Answer answer() override { return told_answer(told_); }

private:
	const std::string client_;
	const Clock::time_point until_;
	ExperimentTold told_;
};

class EndOfExperimentWork : public Work {
public:
	explicit EndOfExperimentWork(std::string client) : client_(std::move(client)) {}

	Progress step() override {
		Experiment &experiment = Experiment::shared();
		told_ = experiment.told(client_);
		ran_ = experiment.is_running();
		if (ran_ && !told_.is_foreign) {
			experiment.end(told_.measures ? "You ended it before the measurement was complete." : "You ended it.");
			told_ = experiment.told(client_);
		}
		return Progress::DONE;
	}
	Answer answer() override {
		if (ran_ && told_.is_foreign) {
			return Answer::refusal(code::BUSY, "Another agent began this experiment, and only that agent or the person can end it. It ends by itself in " + std::to_string(told_.left_s) + " s.");
		}
		return told_answer(told_);
	}

private:
	const std::string client_;
	bool ran_ = false;
	ExperimentTold told_;
};

std::string client_of(const JsonObject &arguments) {
	return std::string(arguments.text("client").value_or(""));
}

std::unique_ptr<Work> begin_work(const JsonObject &arguments, Answer &refusal) {
	const auto refuse = [&refusal](std::string text) {
		refusal = Answer::refusal(code::BAD_VALUE, std::move(text));
		return nullptr;
	};
	std::vector<Asked> asked;
	for (const JsonObject &one : arguments.objects("changes")) {
		const auto text_of = [&one](const char *name) { return std::string(one.text(name).value_or("")); };
		Asked change{ text_of("path"), text_of("property"), text_of("global"), asked_value(one, "value"), asked_value(one, "back") };
		if (change.global.empty() == (change.path.empty() || change.property.empty())) {
			return refuse("Each change needs `path` and `property`, or `global`, the name of a global shader parameter.");
		}
		if (logic::has_secret_name(change.property) || logic::has_secret_name(change.global)) {
			refusal = Answer::refusal(code::NOT_ALLOWED, "The name " + change.property + change.global + " says that its value is private, so it is not changed.");
			return nullptr;
		}
		asked.push_back(std::move(change));
	}
	if (asked.empty() || asked.size() > MOST_CHANGES) {
		return refuse("`changes` has 1 to " + std::to_string(MOST_CHANGES) + " entries.");
	}
	Experiment::Plan plan;
	plan.client = client_of(arguments);
	plan.measures = arguments.flag("measure").value_or(true);
	plan.renews = arguments.flag("hold").value_or(false);
	plan.keep_s = arguments.number("keep_s").value_or(DEFAULT_KEEP_S);
	if (plan.keep_s < 1 || plan.keep_s > Experiment::MOST_KEPT_S) {
		return refuse("`keep_s` is from 1 to " + std::to_string(Experiment::MOST_KEPT_S) + ".");
	}
	return std::make_unique<BeginWork>(std::move(asked), std::move(plan), arguments.flag("allow_connected").value_or(false));
}

} // namespace

void add_experiment_calls(std::vector<Call> &calls) {
	calls.push_back({ "experiment_begin", nullptr, &begin_work, true, &Rights::change });
	calls.push_back({ "experiment_status", nullptr, [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 return std::make_unique<StatusOfExperimentWork>(client_of(arguments), std::clamp(arguments.number("wait_s").value_or(0), std::int64_t{ 0 }, MOST_WAIT_S));
					 },
			false, &Rights::change });
	calls.push_back({ "experiment_end", nullptr, [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 return std::make_unique<EndOfExperimentWork>(client_of(arguments));
					 },
			true, &Rights::change });
}

} // namespace gubbins::remote
