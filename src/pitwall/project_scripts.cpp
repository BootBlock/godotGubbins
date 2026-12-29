#include "pitwall/project_scripts.h"

#include <system_error>
#include <utility>

#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/script_hash.h"
#include "modules/remote/platform/system.h"

namespace gubbins::pitwall {

namespace {

constexpr std::size_t MOST_FILE_BYTES = std::size_t{ 8 } << 20;
/// Deeper than any project. A link that leads back into its own folder ends here.
constexpr int MOST_DEPTH = 32;

} // namespace

bool ProjectScripts::read_all(const Interest &interest) {
	namespace fs = std::filesystem;
	std::map<std::string, Script> scripts;
	unread_ = 0;
	struct Folder {
		fs::path path;
		std::string name;
		int depth = 0;
	};
	std::vector<Folder> folders{ { remote::path_of(folder_), "res://", 0 } };
	while (!folders.empty()) {
		if (interest.has_ended()) {
			return false;
		}
		const Folder folder = std::move(folders.back());
		folders.pop_back();
		std::error_code error;
		std::error_code no_file;
		// As the engine: it does not look into such a folder.
		if (fs::exists(folder.path / ".gdignore", no_file)) {
			continue;
		}
		for (fs::directory_iterator entry(folder.path, error); !error && entry != fs::directory_iterator(); entry.increment(error)) {
			const std::string name = remote::text_of(entry->path().filename());
			std::error_code no_entry;
			if (name.starts_with(".")) {
				continue;
			}
			if (entry->is_directory(no_entry)) {
				if (folder.depth < MOST_DEPTH) {
					folders.push_back({ entry->path(), folder.name + name + "/", folder.depth + 1 });
				}
				continue;
			}
			if (!name.ends_with(".gd")) {
				continue;
			}
			const std::string path = folder.name + name;
			const std::uintmax_t size = entry->file_size(no_entry);
			const fs::file_time_type changed = entry->last_write_time(no_entry);
			if (const auto known = scripts_.find(path); known != scripts_.end() && known->second.size == size && known->second.changed == changed) {
				scripts.insert(scripts_.extract(known));
				continue;
			}
			if (const std::optional<std::string> text = remote::read_file(remote::text_of(entry->path()), MOST_FILE_BYTES)) {
				scripts.emplace(path, Script{ size, changed, remote::script_hash(*text), script_facts(path, *text) });
			} else {
				++unread_;
			}
		}
		unread_ += error ? 1 : 0;
	}
	scripts_ = std::move(scripts);
	return true;
}

std::optional<ProjectScripts::Loops> ProjectScripts::loops(const FrameSignals &signals, const Interest &interest) {
	const std::lock_guard lock(mutex_);
	if (!read_all(interest)) {
		return std::nullopt;
	}
	ScriptList list;
	for (const auto &[path, script] : scripts_) {
		list.emplace(path, &script.facts);
	}
	const std::optional<std::string> project = remote::read_file(folder_ + "/project.godot", MOST_FILE_BYTES);
	Loops found{ wait_loops(list, autoload_scripts(project.value_or("")), signals), {}, unread_ + (project.has_value() ? 0 : 1) };
	for (const WaitLoop &loop : found.loops) {
		found.hashes.try_emplace(loop.script, scripts_.at(loop.script).hash);
	}
	return found;
}

} // namespace gubbins::pitwall
