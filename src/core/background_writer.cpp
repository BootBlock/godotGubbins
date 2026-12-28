#include "core/background_writer.h"

#include <algorithm>
#include <utility>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/text.h"

namespace gubbins {

namespace {

godot::String two_digits(int64_t value) {
	return godot::String::num_int64(value).pad_zeros(2);
}

/// The time now, UTC, as a file name writes it: `20261218-153012`.
godot::String file_time() {
	const godot::Dictionary now = godot::Time::get_singleton()->get_datetime_dict_from_system(true);
	return godot::String::num_int64(now["year"]) + two_digits(now["month"]) + two_digits(now["day"]) + "-" +
			two_digits(now["hour"]) + two_digits(now["minute"]) + two_digits(now["second"]);
}

} // namespace

godot::String WriteJob::file_name(std::string_view extension) const {
	return name_ + string_of(extension);
}

godot::Error WriteJob::write_json(std::string_view extension, const std::string &json) const {
	return write_clean(extension, redactor_.redact_json(json).text);
}

godot::Error WriteJob::write_clean(std::string_view extension, const std::string &text) const {
	const godot::Ref<godot::FileAccess> file =
			godot::FileAccess::open(folder_.path_join(file_name(extension)), godot::FileAccess::WRITE);
	if (file.is_null()) {
		return godot::FileAccess::get_open_error();
	}
	// The UTF-8 bytes as they are: no copy through an engine string, however long the text.
	file->store_buffer(reinterpret_cast<const uint8_t *>(text.data()), static_cast<uint64_t>(text.size()));
	const godot::Error error = file->get_error();
	file->close();
	return error;
}

void WriteJob::run(void *data) {
	WriteJob &job = *static_cast<WriteJob *>(data);
	godot::Error error = godot::DirAccess::make_dir_recursive_absolute(job.folder_);
	if (error == godot::ERR_ALREADY_EXISTS) {
		error = godot::OK;
	}
	job.error_ = error == godot::OK ? job.write() : error;
	// The job's last act: its announcement names it, so it is announced however soon the main thread runs it, even
	// before the pool marks this task complete.
	callable_mp_static(job.finish_).bind(job.owner_id_, job.serial_).call_deferred();
}

BackgroundWriter::~BackgroundWriter() {
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	for (const std::unique_ptr<WriteJob> &job : jobs_) {
		pool->wait_for_task_completion(job->task_);
	}
}

const logic::Redactor &BackgroundWriter::redaction(const godot::Ref<GubbinsRedactor> &chosen) {
	if (chosen.is_valid()) {
		return chosen->rules();
	}
	if (game_redactor_.is_null()) {
		game_redactor_ = GubbinsRedactor::for_this_game();
	}
	return game_redactor_->rules();
}

bool BackgroundWriter::holds_name(const godot::String &name) const {
	return std::any_of(jobs_.begin(), jobs_.end(), [&name](const std::unique_ptr<WriteJob> &job) {
		return job->name_ == name;
	});
}

godot::String BackgroundWriter::free_name(const godot::String &folder, const godot::String &stem,
		std::span<const std::string_view> extensions) const {
	const godot::String dated = stem + godot::String("-") + file_time();
	const auto taken = [&](const godot::String &name) {
		return holds_name(name) || std::any_of(extensions.begin(), extensions.end(), [&](std::string_view extension) {
			return godot::FileAccess::file_exists(folder.path_join(name + string_of(extension)));
		});
	};
	godot::String name = dated;
	for (int suffix = 2; taken(name); ++suffix) {
		name = dated + godot::String("-") + godot::String::num_int64(suffix);
	}
	return name;
}

void BackgroundWriter::start_job(std::unique_ptr<WriteJob> job, const godot::String &folder, const godot::String &name,
		const logic::Redactor &redactor, void (*finish)(uint64_t owner_id, uint64_t serial)) {
	job->folder_ = godot::ProjectSettings::get_singleton()->globalize_path(folder);
	job->name_ = name;
	job->redactor_ = redactor;
	job->owner_id_ = owner_->get_instance_id();
	job->serial_ = ++last_serial_;
	job->finish_ = finish;
	WriteJob *running = job.get();
	jobs_.push_back(std::move(job));
	running->task_ = godot::WorkerThreadPool::get_singleton()->add_native_task(&WriteJob::run, running, false,
			"godotGubbins background writing");
}

void BackgroundWriter::collect(uint64_t serial) {
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	std::vector<std::unique_ptr<WriteJob>> finished;
	for (auto job = jobs_.begin(); job != jobs_.end();) {
		if (serial != EVERY_JOB && (*job)->serial_ != serial) {
			++job;
			continue;
		}
		// A job named by its announcement is at its last statement: this wait is the moment it takes to return.
		pool->wait_for_task_completion((*job)->task_);
		finished.push_back(std::move(*job));
		job = jobs_.erase(job);
	}
	// The state first, then the announcements, so a listener that writes again finds it whole.
	for (const std::unique_ptr<WriteJob> &job : finished) {
		announce_(*owner_, *job);
	}
}

} // namespace gubbins
