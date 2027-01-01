#include "modules/remote/reload_work.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/logic/load_order.h"
#include "core/logic/script_parts.h"
#include "core/text.h"
#include "core/tree_walk.h"
#include "modules/remote/code_place.h"
#include "modules/remote/experiment.h"
#include "modules/remote/experiment_answer.h"
#include "modules/remote/logic/reload_texts.h"

namespace gubbins::remote {

namespace {

constexpr std::size_t MOST_FILES = 16;
constexpr std::int64_t NODES_A_STEP = 64;
constexpr std::size_t SCRIPTS_A_STEP = 8;
const char *const SCRIPT_CLASS = "GDScript";

/// Reads the files from the disk, on a thread of the engine: the new code, and which scripts of the project are loaded.
class DiskReading {
public:
	DiskReading(const std::vector<std::string> &files, bool has_scripts) : has_scripts_(has_scripts) {
		for (const std::string &file : files) {
			codes_.try_emplace(file);
		}
		task_ = godot::WorkerThreadPool::get_singleton()->add_native_task(&DiskReading::run, this, false, "godotGubbins reload");
	}
	~DiskReading() {
		if (!is_collected_) {
			godot::WorkerThreadPool::get_singleton()->wait_for_task_completion(task_);
		}
	}
	DiskReading(const DiskReading &) = delete;
	DiskReading &operator=(const DiskReading &) = delete;

	bool is_ready() {
		godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
		if (!is_collected_ && pool->is_task_completed(task_)) {
			// The pool forgets a task only once it is waited for.
			pool->wait_for_task_completion(task_);
			is_collected_ = true;
		}
		return is_collected_;
	}

	/// By file: its code. A file that is not there has none.
	const std::map<std::string, godot::String> &codes() const { return codes_; }
	/// The paths of the scripts that the game has loaded.
	const std::vector<godot::String> &loaded() const { return loaded_; }

private:
	static void run(void *self) { static_cast<DiskReading *>(self)->read(); }

	void read() {
		for (auto &[path, code] : codes_) {
			code = godot::FileAccess::get_file_as_string(string_of(path));
		}
		std::vector<godot::String> folders;
		if (has_scripts_) {
			folders.push_back("res://");
		}
		const godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
		while (!folders.empty()) {
			const godot::String folder = folders.back();
			folders.pop_back();
			for (const godot::String &name : godot::DirAccess::get_directories_at(folder)) {
				if (!name.begins_with(".")) {
					folders.push_back(folder.path_join(name));
				}
			}
			for (const godot::String &name : godot::DirAccess::get_files_at(folder)) {
				if (const godot::String path = folder.path_join(name); name.ends_with(".gd") && const_cast<godot::ResourceLoader *>(loader)->has_cached(path)) {
					loaded_.push_back(path);
				}
			}
		}
	}

	const bool has_scripts_;
	std::map<std::string, godot::String> codes_;
	std::vector<godot::String> loaded_;
	std::int64_t task_ = 0;
	bool is_collected_ = false;
};

/// The scripts that the game has loaded, with what their classes extend.
class LoadedScripts {
public:
	void add(const godot::Ref<godot::Script> &script) {
		if (script.is_null() || script->get_class() != godot::String(SCRIPT_CLASS) || script->get_path().is_empty()) {
			return;
		}
		const std::string path = utf8_of(script->get_path());
		if (!scripts_.try_emplace(path, script).second) {
			return;
		}
		add_class(script, path);
		if (const godot::String code = script->get_source_code(); code.contains("Thread") || code.contains("WorkerThreadPool")) {
			if (logic::starts_threads(utf8_of(code))) {
				with_threads_.push_back(path);
			}
		}
	}

	/// By script: those that own the classes that it extends. Call it after the last `add`.
	logic::ScriptBases bases() const {
		logic::ScriptBases bases;
		for (const auto &[path, extended] : extended_) {
			std::set<std::string> &own = bases[path];
			for (const std::uint64_t base : extended) {
				if (const auto owner = owners_.find(base); owner != owners_.end() && owner->second != path) {
					own.insert(owner->second);
				}
			}
		}
		return bases;
	}
	godot::Ref<godot::Script> find(const std::string &path) const {
		const auto found = scripts_.find(path);
		return found == scripts_.end() ? godot::Ref<godot::Script>() : found->second;
	}
	/// The file of the class `script`, also of an inner class. Empty for one that was not added.
	std::string file_of(std::uint64_t script) const {
		const auto owner = owners_.find(script);
		return owner == owners_.end() ? std::string() : owner->second;
	}
	/// The scripts that start threads.
	const std::vector<std::string> &with_threads() const { return with_threads_; }

private:
	void add_class(const godot::Ref<godot::Script> &one, const std::string &path) {
		if (!owners_.try_emplace(one->get_instance_id(), path).second) {
			return;
		}
		if (const godot::Ref<godot::Script> base = one->get_base_script(); base.is_valid()) {
			extended_[path].push_back(base->get_instance_id());
		}
		const godot::Array constants = one->get_script_constant_map().values();
		for (std::int64_t index = 0; index < constants.size(); ++index) {
			// An inner class has no path. A script that a constant loads has one.
			if (const godot::Ref<godot::Script> inner = constants[index]; inner.is_valid() && inner->get_path().is_empty()) {
				add_class(inner, path);
			}
		}
	}

	std::map<std::string, godot::Ref<godot::Script>> scripts_;
	/// By the id of a class, also an inner one: the script that has it.
	std::unordered_map<std::uint64_t, std::string> owners_;
	std::map<std::string, std::vector<std::uint64_t>> extended_;
	std::vector<std::string> with_threads_;
};

bool is_script(const std::string &path) {
	return !path.ends_with(".gdshader") && !path.ends_with(".gdshaderinc");
}

class ReloadWork : public Work {
public:
	struct Asked {
		std::vector<std::string> files;
		std::set<std::string> accepted;
		bool allows_connected = false;
	};

	ReloadWork(Asked asked, Experiment::Plan plan) : asked_(std::move(asked)), plan_(std::move(plan)), client_(plan_.client) {}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			problem_ = asked_.allows_connected || !is_game_connected() ? std::string() : CONNECTED_REFUSAL;
			if (!problem_.empty()) {
				return Progress::DONE;
			}
			const bool has_scripts = std::any_of(asked_.files.begin(), asked_.files.end(), is_script);
			disk_ = std::make_unique<DiskReading>(asked_.files, has_scripts);
			if (has_scripts) {
				walk_.begin();
			}
			return Progress::NEXT_FRAME;
		}
		if (!disk_->is_ready()) {
			return Progress::NEXT_FRAME;
		}
		const godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
		const std::vector<godot::String> &loaded = disk_->loaded();
		if (next_ < loaded.size()) {
			for (const std::size_t end = std::min(next_ + SCRIPTS_A_STEP, loaded.size()); next_ < end; ++next_) {
				scripts_.add(const_cast<godot::ResourceLoader *>(loader)->load(loaded[next_]));
			}
			return Progress::GOES_ON;
		}
		// A scene can hold scripts, which no folder lists. They can extend one of the files.
		if (walk_.under_way()) {
			walk_.step(NODES_A_STEP, [this](const godot::Node &node) {
				const godot::Ref<godot::Script> script = node.get_script();
				scripts_.add(script);
				if (script.is_valid() && !asked_.allows_connected && is_connected(node.get_multiplayer())) {
					connected_.insert(script->get_instance_id());
				}
				return std::int64_t{ 0 };
			});
			return Progress::GOES_ON;
		}
		problem_ = begin();
		told_ = Experiment::shared().told(client_);
		// The engine's objects go here, on its own thread.
		disk_.reset();
		scripts_ = {};
		plan_.candidates.clear();
		return Progress::DONE;
	}

	Answer answer() override { return problem_.empty() ? told_answer(told_) : Answer::refusal(code::BAD_VALUE, problem_); }

private:
	std::string begin() {
		std::vector<LoadedCode> files;
		std::vector<CodeFile> texts;
		if (std::string problem = collect(files, texts); !problem.empty()) {
			return problem;
		}
		// A part of the tree can have a connection of its own.
		for (const std::uint64_t script : connected_) {
			const std::string path = scripts_.file_of(script);
			if (std::any_of(texts.begin(), texts.end(), [&path](const CodeFile &file) { return file.path == path; })) {
				return CONNECTED_REFUSAL;
			}
		}
		const bool has_scripts = std::any_of(texts.begin(), texts.end(), [](const CodeFile &file) { return file.is_script; });
		ReloadReading reading(texts, godot::OS::get_singleton()->has_feature("editor"));
		if (!reading.problem().empty()) {
			return reading.problem();
		}
		if (has_scripts) {
			for (const std::string &path : scripts_.with_threads()) {
				reading.add(ReloadRisk::THREADS, path);
			}
			if (godot::EngineDebugger::get_singleton()->is_active()) {
				reading.add(ReloadRisk::DEBUGGER, "connected now");
				// A copy with an error would stop the game too, so nothing is tried before the agent accepts that.
				if (std::string refusal = reading.refusal(asked_.accepted, plan_.measures); !refusal.empty()) {
					return refusal;
				}
			}
			if (const std::string errors = script_errors(files); !errors.empty()) {
				return "Nothing changed, because the new code does not load:" + errors;
			}
			std::vector<LoadedCode> old = files;
			for (LoadedCode &file : old) {
				file.wanted = code_of(file.resource);
			}
			if (const std::string errors = script_errors(old); !errors.empty()) {
				reading.add(ReloadRisk::UNDO, errors + "\n ");
			}
		}
		if (std::string refusal = reading.refusal(asked_.accepted, plan_.measures); !refusal.empty()) {
			return refusal;
		}
		plan_.notes = reading.notes();
		if (texts.size() > static_cast<std::size_t>(std::count_if(texts.begin(), texts.end(), [](const CodeFile &file) { return file.is_script; })) &&
				godot::DisplayServer::get_singleton()->get_name() == godot::String("headless")) {
			plan_.notes.push_back("This game draws nothing, so nobody compiled the shaders. An error in them does not show here.");
		}
		Experiment::Candidate candidate;
		candidate.name = "the new code";
		candidate.changes_line = reading.changes_line();
		godot::PackedStringArray wanted;
		for (const LoadedCode &file : files) {
			wanted.push_back(file.wanted);
		}
		candidate.changes.emplace_back(code_place(files), wanted);
		plan_.candidates.push_back(std::move(candidate));
		const bool measures = plan_.measures;
		if (std::string problem = Experiment::shared().begin(std::move(plan_)); !problem.empty()) {
			return problem;
		}
		// Without a measurement the code is there now, or it did not load.
		const ExperimentTold told = Experiment::shared().told(client_);
		return !measures && told.state == ExperimentState::ENDED ? told.problem : std::string();
	}

	/// Finds the files in the game, those that extend them, and the order in which they load. Answers what is wrong, or empty.
	std::string collect(std::vector<LoadedCode> &files, std::vector<CodeFile> &texts) {
		std::set<std::string> changed;
		// An include first, because the shaders that use it compile as it changes.
		std::vector<std::string> shaders;
		for (const std::string &path : asked_.files) {
			const godot::String &code = disk_->codes().at(path);
			const godot::Ref<godot::Resource> resource = loaded(path);
			if (code.is_empty()) {
				return path + " is not there, or it is empty.";
			}
			if (resource.is_null()) {
				return path + " is not loaded in this game, so there is nothing to change. The game reads the file when it first uses it. Leave it out.";
			}
			if (code_of(resource).is_empty()) {
				return path + ": this game has no text of the code, as in an export with compiled scripts. Start the project itself.";
			}
			if (code_of(resource) == code) {
				return path + ": the game has the code of this file already. Save your change first, or leave the file out.";
			}
			if (is_script(path)) {
				changed.insert(path);
			} else {
				shaders.insert(path.ends_with(".gdshaderinc") ? shaders.begin() : shaders.end(), path);
			}
		}
		std::vector<std::string> order = logic::load_order(scripts_.bases(), changed);
		order.insert(order.end(), shaders.begin(), shaders.end());
		for (const std::string &path : order) {
			const godot::Ref<godot::Resource> resource = loaded(path);
			const godot::String before = code_of(resource);
			const auto given = disk_->codes().find(path);
			const godot::String after = given == disk_->codes().end() ? before : given->second;
			files.push_back({ resource, after });
			texts.push_back({ path, utf8_of(before), utf8_of(after), is_script(path) });
		}
		return {};
	}

	godot::Ref<godot::Resource> loaded(const std::string &path) const {
		if (is_script(path)) {
			return scripts_.find(path);
		}
		godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
		return loader->has_cached(string_of(path)) ? loader->load(string_of(path)) : godot::Ref<godot::Resource>();
	}

	const Asked asked_;
	Experiment::Plan plan_;
	const std::string client_;
	bool has_begun_ = false;
	std::unique_ptr<DiskReading> disk_;
	std::size_t next_ = 0;
	TreeWalk walk_;
	LoadedScripts scripts_;
	/// The classes of the nodes that other computers are connected to.
	std::set<std::uint64_t> connected_;
	std::string problem_;
	ExperimentTold told_;
};

} // namespace

std::unique_ptr<Work> reload_work(const JsonObject &arguments, Answer &refusal) {
	const auto refuse = [&refusal](std::string text) {
		refusal = Answer::refusal(code::BAD_VALUE, std::move(text));
		return nullptr;
	};
	ReloadWork::Asked asked;
	std::set<std::string> names;
	for (const std::string_view file : arguments.texts("files")) {
		std::string path(file);
		if (std::string reason = no_code_reason(path); !reason.empty()) {
			return refuse(std::move(reason));
		}
		if (names.insert(path).second) {
			asked.files.push_back(std::move(path));
		}
	}
	if (asked.files.empty() || asked.files.size() > MOST_FILES) {
		return refuse("`files` has 1 to " + std::to_string(MOST_FILES) + " scripts and shaders that changed on the disk, such as \"res://player.gd\".");
	}
	for (const std::string_view accepted : arguments.texts("accept")) {
		if (std::find(RISK_NAMES.begin(), RISK_NAMES.end(), accepted) == RISK_NAMES.end()) {
			return refuse("`accept` does not know " + std::string(accepted) + ". Call it without `accept` first: the answer names what to accept.");
		}
		asked.accepted.emplace(accepted);
	}
	asked.allows_connected = arguments.flag("allow_connected").value_or(false);
	Experiment::Plan plan;
	plan.client = std::string(arguments.text("client").value_or(""));
	plan.measures = arguments.flag("measure").value_or(true);
	if (std::string problem = read_change_time(arguments, plan.time); !problem.empty()) {
		return refuse(std::move(problem));
	}
	return std::make_unique<ReloadWork>(std::move(asked), std::move(plan));
}

} // namespace gubbins::remote
