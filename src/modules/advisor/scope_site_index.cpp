#include "modules/advisor/scope_site_index.h"

#include <set>
#include <utility>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/text.h"

namespace gubbins {

namespace {

constexpr const char *PROJECT_ROOT = "res://";
/// The folder of the project's add-ons, this one among them: their scopes are not the project's to rewrite.
constexpr const char *ADDONS = "res://addons";
constexpr const char *IGNORE_FILE = ".gdignore";
/// What a script that begins a scope names; one without it is not read further.
constexpr std::string_view SCOPE_CLASS = "GubbinsScope";

} // namespace

ScopeSiteIndex::~ScopeSiteIndex() {
	cancel();
}

void ScopeSiteIndex::refresh() {
	if (job_ != nullptr) {
		return;
	}
	job_ = std::make_unique<Job>();
	job_->files = files_;
	job_->task = godot::WorkerThreadPool::get_singleton()->add_native_task(
			&ScopeSiteIndex::run, job_.get(), false, "godotGubbins scope index");
}

bool ScopeSiteIndex::collect() {
	if (job_ == nullptr) {
		return true;
	}
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	if (!pool->is_task_completed(job_->task)) {
		return false;
	}
	// The pool forgets a task only once it is waited for.
	pool->wait_for_task_completion(job_->task);
	files_ = std::move(job_->files);
	lacks_source_ = job_->lacks_source;
	job_.reset();
	return true;
}

void ScopeSiteIndex::cancel() {
	if (job_ == nullptr) {
		return;
	}
	job_->cancelled.store(true, std::memory_order_relaxed);
	godot::WorkerThreadPool::get_singleton()->wait_for_task_completion(job_->task);
	job_.reset();
}

void ScopeSiteIndex::run(void *job) {
	walk(*static_cast<Job *>(job));
}

void ScopeSiteIndex::walk(Job &job) {
	ScriptFiles found;
	bool compiled = false;
	std::vector<godot::String> folders{ PROJECT_ROOT };
	while (!folders.empty()) {
		if (job.cancelled.load(std::memory_order_relaxed)) {
			return;
		}
		const godot::String folder = folders.back();
		folders.pop_back();
		if (folder == godot::String(ADDONS) || godot::FileAccess::file_exists(folder.path_join(IGNORE_FILE))) {
			continue;
		}
		for (const godot::String &name : godot::DirAccess::get_directories_at(folder)) {
			if (!name.begins_with(".")) {
				folders.push_back(folder.path_join(name));
			}
		}
		for (const godot::String &name : godot::DirAccess::get_files_at(folder)) {
			compiled = compiled || name.ends_with(".gdc");
			if (!name.ends_with(".gd")) {
				continue;
			}
			if (job.cancelled.load(std::memory_order_relaxed)) {
				return;
			}
			const godot::String path = folder.path_join(name);
			const std::uint64_t modified = godot::FileAccess::get_modified_time(path);
			std::string key = utf8_of(path);
			const auto known = job.files.find(key);
			if (known != job.files.end() && known->second.modified == modified) {
				found.insert_or_assign(std::move(key), std::move(known->second));
				continue;
			}
			ScriptFile file;
			file.modified = modified;
			const std::string source = utf8_of(godot::FileAccess::get_file_as_string(path));
			file.source = source_mark(source);
			if (source.find(SCOPE_CLASS) != std::string::npos) {
				advisor::StaticRead read = advisor::StaticRead::of(source);
				if (!read.scopes().empty()) {
					file.read = std::make_shared<const advisor::StaticRead>(std::move(read));
				}
			}
			found.insert_or_assign(std::move(key), std::move(file));
		}
	}
	job.lacks_source = compiled && found.empty();
	job.files = std::move(found);
}

std::vector<std::string> ScopeSiteIndex::names() const {
	std::set<std::string> found;
	for (const auto &[path, file] : files_) {
		if (file.read != nullptr) {
			for (const advisor::ScopeSite &site : file.read->scopes()) {
				if (!site.name.empty()) {
					found.insert(site.name);
				}
			}
		}
	}
	return std::vector<std::string>(found.begin(), found.end());
}

std::vector<ScopePlace> ScopeSiteIndex::places_of(std::string_view name) const {
	std::vector<ScopePlace> places;
	for (const auto &[path, file] : files_) {
		if (file.read == nullptr) {
			continue;
		}
		for (std::size_t index = 0; index < file.read->scopes().size(); ++index) {
			if (file.read->scopes()[index].name == name) {
				places.push_back(ScopePlace{ path, file.source, file.read, index });
			}
		}
	}
	return places;
}

} // namespace gubbins
