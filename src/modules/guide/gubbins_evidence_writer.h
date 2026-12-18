#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/background_writer.h"
#include "core/gubbins_redactor.h"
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
/// `WorkerThreadPool` (`BackgroundWriter`), so no frame waits on the disk. `written` is emitted on the main thread once
/// both files are written (or failed). A writer let go waits for its writing to finish. With the guide module off it
/// writes nothing.
class GubbinsEvidenceWriter : public godot::RefCounted {
	GDCLASS(GubbinsEvidenceWriter, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The folder the bundles are written to.
	static constexpr const char *FOLDER = "user://gubbins/evidence";

	GubbinsEvidenceWriter();

	/// Starts writing `evidence`'s bundle, sets its `evidence_file` to the JSON file's name, and answers that name
	/// (never a path), or empty (with nothing done) while the guide module is off or with no finding.
	godot::String write(const godot::Ref<GubbinsEvidence> &evidence);
	/// Whether a bundle it started is still being written, or written but not yet announced.
	bool is_writing() const { return files_.is_writing(); }
	/// Waits for every bundle it started and emits their `written` now: for a tool or a check, never a frame.
	void wait() { files_.wait(); }

	void set_redactor(const godot::Ref<GubbinsRedactor> &redactor) { redactor_ = redactor; }
	godot::Ref<GubbinsRedactor> get_redactor() const { return redactor_; }

	/// Its background writing, which announces each bundle written.
	BackgroundWriter &background_writer() { return files_; }

private:
	static void announce(godot::Object &owner, const WriteJob &job);

	godot::Ref<GubbinsRedactor> redactor_;
	BackgroundWriter files_;
};

} // namespace gubbins
