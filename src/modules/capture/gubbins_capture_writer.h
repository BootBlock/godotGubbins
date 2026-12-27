#pragma once

#include <cstdint>
#include <memory>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/background_writer.h"
#include "core/gubbins_redactor.h"
#include "modules/capture/gubbins_capture.h"
#include "modules/capture/gubbins_hitch.h"
#include "modules/capture/logic/capture_names.h"

namespace gubbins {

/// Exports a capture to `user://gubbins/captures/capture-<date>-<time>` (UTC; `-2`, `-3`... where one of that name
/// exists), or a hitch (`write_hitch`) to `hitch-<date>-<time>` there, in any of three formats: `.csv` (PresentMon-style columns), `.json` (the summary and every frame) and
/// `.trace.json` (a Chrome trace, which Perfetto and chrome://tracing open). Every file is redacted as a prompt is, by
/// its `redactor` (null: `GubbinsRedactor.for_this_game()`, made once); screenshots and save data are never written.
///
/// `write` takes the snapshot on the calling (main) thread (the capture's record, shared, never copied, and the names
/// and summary it needs, each scope's name redacted as a text of its own) and hands the writing to the engine's `WorkerThreadPool` (`BackgroundWriter`), so no frame
/// waits on the disk. `written` is emitted on the main thread once every file is written (or one failed), with the file
/// names (never paths). A writer let go waits for its writing to finish. With the capture module off it writes nothing.
class GubbinsCaptureWriter : public godot::RefCounted {
	GDCLASS(GubbinsCaptureWriter, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The formats `write` writes, any together.
	enum Format {
		FORMAT_CSV = 1,
		FORMAT_JSON = 2,
		FORMAT_TRACE = 4,
		FORMAT_ALL = FORMAT_CSV | FORMAT_JSON | FORMAT_TRACE,
	};

	/// The folder the captures are written to.
	static constexpr const char *FOLDER = "user://gubbins/captures";

	GubbinsCaptureWriter();

	/// Starts writing the capture `source` in `formats` and answers the files' name without its extension (never a path), or empty
	/// (with nothing done) while the capture module is off, with no capture, one that records still or one with no
	/// frame, or with no format.
	godot::String write(const godot::Ref<GubbinsCapture> &source, int64_t formats = FORMAT_ALL);
	/// Starts writing the hitch `hitch`'s frames in `formats`, its summary (`GubbinsHitch.to_dictionary`) in the
	/// export's as `hitch`, and answers the files' name, as `write` does.
	godot::String write_hitch(const godot::Ref<GubbinsHitch> &hitch, int64_t formats = FORMAT_ALL);
	/// Whether an export it started is still being written, or written but not yet announced.
	bool is_writing() const { return files_.is_writing(); }
	/// Waits for every export it started and emits their `written` now: for a tool or a check, never a frame.
	void wait() { files_.wait(); }

	void set_redactor(const godot::Ref<GubbinsRedactor> &redactor) { redactor_ = redactor; }
	godot::Ref<GubbinsRedactor> get_redactor() const { return redactor_; }

	/// Its background writing, which announces each export written.
	BackgroundWriter &background_writer() { return files_; }

private:
	static void announce(godot::Object &owner, const WriteJob &job);
	/// Whether an export in `formats` can be written: the capture module runs, and a format is asked for.
	bool can_write(int64_t formats) const;
	/// The names an export of `record` writes, each scope's and each GPU pass's redacted.
	capture::CaptureNames snapshot_names(const capture::CaptureRecord &record);
	/// Starts writing `record` in `formats` with `names` and `summary`, its files named from `stem`.
	godot::String start_export(const std::shared_ptr<const capture::CaptureRecord> &record, capture::CaptureNames names,
			godot::Dictionary summary, const char *stem, int64_t formats);

	godot::Ref<GubbinsRedactor> redactor_;
	BackgroundWriter files_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsCaptureWriter::Format);
