#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_redactor.h"
#include "core/gubbins_sampler.h"
#include "core/logic/redactor.h"
#include "modules/guide/gubbins_evidence.h"

namespace gubbins {

/// Exports a finding's evidence bundle for a developer to attach to a prompt: the evidence as JSON
/// (`GubbinsEvidence.to_dictionary`) and the frame history (each part of the last frames the sampler holds, oldest
/// first) as CSV beside it, to `user://gubbins/evidence/<rule>-<date>-<time>.json` and `.csv` (UTC; `-2`, `-3`... where
/// one of that name exists). Both are redacted as a prompt is, by its `redactor` (null: `GubbinsRedactor.for_this_game()`,
/// made once). Screenshots and save data are never part of it.
///
/// `write` takes the snapshot on the calling (main) thread, a copy of the evidence and of the frame history (only
/// where the sampler is already on: it is never turned on for this), and hands the writing to the engine's
/// `WorkerThreadPool`, so no frame waits on the disk. `written` is emitted on the main thread once both files are
/// written (or failed). A writer let go waits for its writing to finish. With the guide module off it writes nothing.
class GubbinsEvidenceWriter : public godot::RefCounted {
	GDCLASS(GubbinsEvidenceWriter, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The folder the bundles are written to.
	static constexpr const char *FOLDER = "user://gubbins/evidence";

	// Out of line, where `Job` is whole.
	GubbinsEvidenceWriter();
	~GubbinsEvidenceWriter() override;

	/// Starts writing `evidence`'s bundle, sets its `evidence_file` to the JSON file's name, and answers that name
	/// (never a path), or empty (with nothing done) while the guide module is off or with no finding.
	godot::String write(const godot::Ref<GubbinsEvidence> &evidence);
	/// Whether a bundle it started is still being written, or written but not yet announced.
	bool is_writing() const { return !jobs_.empty(); }
	/// Waits for every bundle it started and emits their `written` now: for a tool or a check, never a frame.
	void wait();

	void set_redactor(const godot::Ref<GubbinsRedactor> &redactor) { redactor_ = redactor; }
	godot::Ref<GubbinsRedactor> get_redactor() const { return redactor_; }

private:
	struct Job;

	/// What `collect` is given to announce every job; a job's own serial is never it.
	static constexpr uint64_t EVERY_JOB = 0;

	static void write_job(void *job);
	/// Announces the job `serial` once its worker posts it, on the main thread; a writer let go meanwhile, or a job
	/// `wait` announced already, is passed over.
	static void finish(uint64_t writer_id, uint64_t serial);
	/// Waits for the job `serial` (each job for `EVERY_JOB`) and announces it.
	void collect(uint64_t serial);

	godot::Ref<GubbinsRedactor> redactor_;
	godot::Ref<GubbinsRedactor> game_redactor_;
	std::vector<std::unique_ptr<Job>> jobs_;
	/// The serial of the last job started, from 1.
	uint64_t last_serial_ = EVERY_JOB;
};

} // namespace gubbins
