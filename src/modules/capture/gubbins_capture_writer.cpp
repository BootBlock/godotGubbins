#include "modules/capture/gubbins_capture_writer.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_info.h"
#include "core/gubbins_modules.h"
#include "core/run_environment.h"
#include "core/text.h"
#include "modules/capture/capture_settings.h"
#include "modules/capture/logic/capture_csv.h"
#include "modules/capture/logic/capture_json.h"
#include "modules/capture/logic/capture_names.h"
#include "modules/capture/logic/capture_trace.h"
#include "modules/capture/scope_recorder.h"

namespace gubbins {

namespace {

const char *const SIGNAL_WRITTEN = "written";
constexpr const char *FILE_STEM = "capture";

/// Each format's flag and its file's extension, in the order `written` names the files.
struct FormatFile {
	int64_t flag;
	std::string_view extension;
};
constexpr std::array<FormatFile, 3> FORMAT_FILES{ {
		{ GubbinsCaptureWriter::FORMAT_CSV, ".csv" },
		{ GubbinsCaptureWriter::FORMAT_JSON, ".json" },
		{ GubbinsCaptureWriter::FORMAT_TRACE, ".trace.json" },
} };
/// Every format's extension: a name is free only where it is free for each, whichever are written.
constexpr std::array<std::string_view, 3> EXTENSIONS{ ".csv", ".json", ".trace.json" };

/// One export: the capture's record, shared, and the names and summary its formats write, copied.
class CaptureJob : public WriteJob {
public:
	std::shared_ptr<const capture::CaptureRecord> record;
	capture::CaptureNames names;
	godot::Dictionary summary;
	int64_t formats = 0;

protected:
	godot::Error write() override {
		const std::string summary_json = utf8_of(godot::JSON::stringify(summary, "", false));
		for (const FormatFile &format : FORMAT_FILES) {
			if ((formats & format.flag) == 0) {
				continue;
			}
			std::string text;
			switch (format.flag) {
				case GubbinsCaptureWriter::FORMAT_CSV:
					text = capture::capture_csv(*record, names);
					break;
				case GubbinsCaptureWriter::FORMAT_JSON:
					text = capture::capture_json(*record, names, summary_json);
					break;
				default:
					text = capture::capture_trace(*record, names, summary_json);
					break;
			}
			const godot::Error error = write_file(format.extension, text);
			if (error != godot::OK) {
				return error;
			}
		}
		return godot::OK;
	}
};

godot::Array strings_of(const std::vector<std::string> &texts) {
	godot::Array strings;
	for (const std::string &text : texts) {
		strings.push_back(string_of(text));
	}
	return strings;
}

/// What a capture's export says of it, besides its frames: the suite's version, where the game ran, and how the
/// capture went.
godot::Dictionary summary_of(const GubbinsCapture &source, const capture::CaptureRecord &record,
		const capture::CaptureNames &names) {
	godot::Array threads;
	for (std::size_t place = 0; place < names.threads.size(); ++place) {
		if ((record.threads() & (std::uint64_t{ 1 } << place)) != 0) {
			threads.push_back(string_of(names.threads[place]));
		}
	}
	godot::Array scopes;
	for (const capture::ScopeId id : record.scope_ids()) {
		scopes.push_back(string_of(names.scopes[id]));
	}
	godot::Dictionary recorded;
	recorded["frames"] = static_cast<int64_t>(record.frames().size());
	recorded["spans"] = static_cast<int64_t>(record.spans().size());
	recorded["max_frames"] = static_cast<int64_t>(record.max_frames());
	recorded["max_spans"] = static_cast<int64_t>(record.max_spans());
	recorded["stopped"] = capture::capture_end_name(record.ended());
	recorded["dropped_spans"] = source.get_dropped_spans();
	recorded["threads"] = threads;
	recorded["scopes"] = scopes;
	recorded["counters"] = strings_of(names.counters);

	godot::Dictionary summary;
	summary["suite_version"] = GubbinsInfo::get_version();
	summary["environment"] = RunEnvironment::gather(*GubbinsHost::get_installed().ptr()).to_dictionary();
	summary["capture"] = recorded;
	return summary;
}

} // namespace

void GubbinsCaptureWriter::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("write", "capture", "formats"), &GubbinsCaptureWriter::write, DEFVAL(FORMAT_ALL));
	ClassDB::bind_method(D_METHOD("is_writing"), &GubbinsCaptureWriter::is_writing);
	ClassDB::bind_method(D_METHOD("wait"), &GubbinsCaptureWriter::wait);
	ClassDB::bind_method(D_METHOD("set_redactor", "redactor"), &GubbinsCaptureWriter::set_redactor);
	ClassDB::bind_method(D_METHOD("get_redactor"), &GubbinsCaptureWriter::get_redactor);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "redactor", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsRedactor",
						 godot::PROPERTY_USAGE_NONE),
			"set_redactor", "get_redactor");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_WRITTEN, PropertyInfo(Variant::PACKED_STRING_ARRAY, "file_names"),
			PropertyInfo(Variant::INT, "error")));
	BIND_ENUM_CONSTANT(FORMAT_CSV);
	BIND_ENUM_CONSTANT(FORMAT_JSON);
	BIND_ENUM_CONSTANT(FORMAT_TRACE);
	BIND_ENUM_CONSTANT(FORMAT_ALL);
}

GubbinsCaptureWriter::GubbinsCaptureWriter() : files_(*this, &GubbinsCaptureWriter::announce) {}

void GubbinsCaptureWriter::announce(godot::Object &owner, const WriteJob &job) {
	const auto &exported = static_cast<const CaptureJob &>(job);
	godot::PackedStringArray file_names;
	for (const FormatFile &format : FORMAT_FILES) {
		if ((exported.formats & format.flag) != 0) {
			file_names.push_back(job.file_name(format.extension));
		}
	}
	owner.emit_signal(SIGNAL_WRITTEN, file_names, job.error());
}

godot::String GubbinsCaptureWriter::write(const godot::Ref<GubbinsCapture> &source, int64_t formats) {
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	if (!GubbinsModules::is_active(CAPTURE_MODULE) || recorder == nullptr || source.is_null() ||
			(formats & FORMAT_ALL) == 0) {
		return godot::String();
	}
	ERR_FAIL_COND_V_MSG(source->is_recording(), godot::String(),
			"GubbinsCaptureWriter.write: the capture records still; stop it first.");
	const std::shared_ptr<const capture::CaptureRecord> record = source->record();
	if (record == nullptr || record->frames().empty()) {
		return godot::String();
	}

	auto job = std::make_unique<CaptureJob>();
	job->record = record;
	job->formats = formats & FORMAT_ALL;
	job->names.scopes = recorder->names_utf8();
	job->names.threads = recorder->thread_names();
	for (const std::string_view id : GubbinsCapture::COUNTER_IDS) {
		job->names.counters.emplace_back(id);
	}
	job->summary = summary_of(*source.ptr(), *record, job->names);
	const godot::String name = files_.free_name(FOLDER, FILE_STEM, EXTENSIONS);
	files_.start<GubbinsCaptureWriter>(std::move(job), FOLDER, name, files_.redaction(redactor_));
	return name;
}

} // namespace gubbins
