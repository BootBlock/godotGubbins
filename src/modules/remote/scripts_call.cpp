#include "modules/remote/scripts_call.h"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>

#include "core/text.h"
#include "modules/remote/logic/script_hash.h"

namespace gubbins::remote {

namespace {

class ScriptsWork : public Work {
public:
	ScriptsWork(std::vector<std::string> paths, std::vector<std::string> hashes) :
			paths_(std::move(paths)), hashes_(std::move(hashes)) {}

	Progress step() override {
		if (read_.size() < paths_.size()) {
			// Only what the engine has: `load` would run the start of a script that the game does not use.
			const godot::Ref<godot::Script> script = godot::ResourceLoader::get_singleton()->get_cached_ref(string_of(paths_[read_.size()]));
			read_.push_back({ script.is_valid(), script.is_valid() && script->has_source_code() ? utf8_of(script->get_source_code()) : std::string() });
		}
		return read_.size() < paths_.size() ? Progress::GOES_ON : Progress::DONE;
	}

	Answer answer() override {
		std::string states;
		for (std::size_t index = 0; index < read_.size(); ++index) {
			const Read &one = read_[index];
			const ScriptState state = !one.is_loaded ? ScriptState::NOT_LOADED
					: one.text.empty()				 ? ScriptState::NO_TEXT
					: script_hash(one.text) == hashes_[index] ? ScriptState::SAME
															  : ScriptState::DIFFERS;
			states.push_back(static_cast<char>(state));
		}
		return { {}, {}, { { "states", std::move(states) } }, {} };
	}

private:
	struct Read {
		bool is_loaded = false;
		std::string text;
	};
	const std::vector<std::string> paths_;
	const std::vector<std::string> hashes_;
	std::vector<Read> read_;
};

std::vector<std::string> owned(const std::vector<std::string_view> &texts) {
	return { texts.begin(), texts.end() };
}

} // namespace

Call scripts_call() {
	return { "scripts", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
				std::vector<std::string> paths = owned(arguments.texts("paths"));
				std::vector<std::string> hashes = owned(arguments.texts("hashes"));
				if (paths.size() != hashes.size()) {
					refusal = Answer::refusal(code::BAD_VALUE, "`hashes` takes one text for each of `paths`.");
					return nullptr;
				}
				return std::make_unique<ScriptsWork>(std::move(paths), std::move(hashes));
			} };
}

} // namespace gubbins::remote
