#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_redactor.h"
#include "core/logic/redactor.h"

namespace gubbins {

class BackgroundWriter;

/// One piece of writing a `BackgroundWriter` runs on a worker thread: everything it writes, copied on the calling
/// thread as it is made (a snapshot, so the game goes on changing what it copied), and its files, each named
/// `<name><extension>` in its folder and redacted as a prompt is before it reaches the disk.
class WriteJob {
public:
	virtual ~WriteJob() = default;
	WriteJob(const WriteJob &) = delete;
	WriteJob &operator=(const WriteJob &) = delete;

	/// Its files' name, without a folder or an extension.
	const godot::String &name() const { return name_; }
	/// The file name (never a path) of its file of `extension` (".json").
	godot::String file_name(std::string_view extension) const;
	/// The first error its writing met, or `OK`.
	godot::Error error() const { return error_; }

protected:
	WriteJob() = default;

	/// Writes every file, on a worker thread, through `write_json` or `write_clean`, and answers the first error. The folder is made.
	virtual godot::Error write() = 0;

	/// Writes `json`, each string of it redacted, to its file of `extension`.
	godot::Error write_json(std::string_view extension, const std::string &json) const;
	/// Writes `text` as it is. For a table whose cells are numbers, or names that were redacted one by one.
	godot::Error write_clean(std::string_view extension, const std::string &text) const;

private:
	friend class BackgroundWriter;

	static void run(void *job);

	godot::String folder_;
	godot::String name_;
	logic::Redactor redactor_;
	godot::Error error_ = godot::OK;
	int64_t task_ = -1;
	uint64_t owner_id_ = 0;
	/// The writer's own number for it, which its announcement names (the pool's task id is not known to the worker).
	uint64_t serial_ = 0;
	/// Announces the job `serial` of the owner `owner_id` on the main thread (`BackgroundWriter::finish_for`).
	void (*finish_)(uint64_t owner_id, uint64_t serial) = nullptr;
};

/// The suite's one way of writing files without a frame waiting on the disk (an evidence bundle, a capture's export):
/// its owner (a `RefCounted` the game holds) copies what it writes into a `WriteJob` on the calling thread, the job
/// writes and redacts on the engine's `WorkerThreadPool`, and its owner announces it on the main thread once it is
/// written (or failed), each job named by its own serial. An owner let go waits for its writing to finish first.
///
/// A file's name is `<stem>-<yyyymmdd>-<hhmmss>` (UTC), with `-2`, `-3`... where a file of that name and one of the
/// job's extensions exists, or a job still writing holds it.
class BackgroundWriter {
public:
	/// Announces `job`, written or failed, on its owner (emits the owner's signal).
	using Announce = void (*)(godot::Object &owner, const WriteJob &job);

	BackgroundWriter(godot::Object &owner, Announce announce) : owner_(&owner), announce_(announce) {}
	~BackgroundWriter();
	BackgroundWriter(const BackgroundWriter &) = delete;
	BackgroundWriter &operator=(const BackgroundWriter &) = delete;

	/// The redactor a job redacts by: `chosen`, or with none `GubbinsRedactor.for_this_game()`, made once.
	const logic::Redactor &redaction(const godot::Ref<GubbinsRedactor> &chosen);

	/// A name for a job's files no file and no job takes: `<stem>-<date>-<time>`, with `-2`, `-3`... where a file of
	/// that name and one of `extensions` exists in `folder` (a `user://` or `res://` path), or a job still writing holds
	/// it. The job that takes it starts before another name is asked for.
	godot::String free_name(const godot::String &folder, const godot::String &stem,
			std::span<const std::string_view> extensions) const;

	/// Starts `job` on the pool: its files named `name` (from `free_name`) in `folder`, redacted by `redactor`. `Owner`
	/// is the owner's class, which answers its writer through `background_writer()`.
	template <typename Owner>
	void start(std::unique_ptr<WriteJob> job, const godot::String &folder, const godot::String &name,
			const logic::Redactor &redactor) {
		start_job(std::move(job), folder, name, redactor, &finish_for<Owner>);
	}

	/// Whether a job it started is still being written, or written but not yet announced.
	bool is_writing() const { return !jobs_.empty(); }
	/// Waits for every job it started and announces them now: for a tool or a check, never a frame.
	void wait() { collect(EVERY_JOB); }

private:
	/// What `collect` is given to announce every job; a job's own serial is never it.
	static constexpr uint64_t EVERY_JOB = 0;

	void start_job(std::unique_ptr<WriteJob> job, const godot::String &folder, const godot::String &name,
			const logic::Redactor &redactor, void (*finish)(uint64_t owner_id, uint64_t serial));

	/// Announces the job `serial` once its worker posts it, on the main thread; an owner let go meanwhile, or a job
	/// `wait` announced already, is passed over.
	template <typename Owner>
	static void finish_for(uint64_t owner_id, uint64_t serial) {
		if (Owner *owner = godot::Object::cast_to<Owner>(godot::ObjectDB::get_instance(owner_id))) {
			owner->background_writer().collect(serial);
		}
	}

	/// Waits for the job `serial` (each job for `EVERY_JOB`) and announces it.
	void collect(uint64_t serial);
	/// Whether a job still writing holds the name `name`.
	bool holds_name(const godot::String &name) const;

	godot::Object *owner_;
	Announce announce_;
	godot::Ref<GubbinsRedactor> game_redactor_;
	std::vector<std::unique_ptr<WriteJob>> jobs_;
	/// The serial of the last job started, from 1.
	uint64_t last_serial_ = EVERY_JOB;
};

} // namespace gubbins
