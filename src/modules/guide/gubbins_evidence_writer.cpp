#include "modules/guide/gubbins_evidence_writer.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_modules.h"
#include "core/gubbins_probes.h"
#include "core/logic/fixed_ring.h"
#include "core/text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_WRITTEN = "written";

/// The parts of the frame the CSV holds, in its columns' order, and their headings.
constexpr std::array<GubbinsSampler::Part, 5> CSV_PARTS{ GubbinsSampler::PART_FRAME, GubbinsSampler::PART_PHYSICS,
	GubbinsSampler::PART_PROCESS, GubbinsSampler::PART_DRAW, GubbinsSampler::PART_WORK };
constexpr std::string_view CSV_HEADING = "frame,frame_ms,physics_ms,process_ms,draw_ms,work_ms\n";

/// `rule_id` as part of a file name: letters, digits, `-` and `_`, anything else `_`.
godot::String file_safe(const godot::String &rule_id) {
	godot::String safe;
	for (int64_t index = 0; index < rule_id.length(); ++index) {
		const char32_t c = rule_id[index];
		const bool kept = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
				c == '_';
		safe += kept ? godot::String::chr(c) : godot::String("_");
	}
	return safe.is_empty() ? godot::String("finding") : safe;
}

godot::String two_digits(int64_t value) {
	return godot::String::num_int64(value).pad_zeros(2);
}

/// The time now, UTC, as a file name writes it: `20261218-153012`.
godot::String file_time() {
	const godot::Dictionary now = godot::Time::get_singleton()->get_datetime_dict_from_system(true);
	return godot::String::num_int64(now["year"]) + two_digits(now["month"]) + two_digits(now["day"]) + "-" +
			two_digits(now["hour"]) + two_digits(now["minute"]) + two_digits(now["second"]);
}

/// Writes `text` to the absolute `path`.
godot::Error write_text(const godot::String &path, const std::string &text) {
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(path, godot::FileAccess::WRITE);
	if (file.is_null()) {
		return godot::FileAccess::get_open_error();
	}
	file->store_string(string_of(text));
	const godot::Error error = file->get_error();
	file->close();
	return error;
}

} // namespace

/// One bundle being written: everything the worker reads, copied on the main thread, and what it answers.
struct GubbinsEvidenceWriter::Job {
	int64_t task = -1;
	uint64_t writer_id = 0;
	/// The writer's own number for it, which its `finish` names (the pool's task id is not known to the worker).
	uint64_t serial = 0;
	godot::String file_name;
	godot::String folder;
	godot::String json_path;
	godot::String csv_path;
	godot::Dictionary bundle;
	/// Each part's history, oldest first, one a `CSV_PARTS`.
	std::array<std::vector<float>, CSV_PARTS.size()> parts;
	logic::Redactor redactor;
	godot::Error error = godot::OK;
};

void GubbinsEvidenceWriter::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("write", "evidence"), &GubbinsEvidenceWriter::write);
	ClassDB::bind_method(D_METHOD("is_writing"), &GubbinsEvidenceWriter::is_writing);
	ClassDB::bind_method(D_METHOD("wait"), &GubbinsEvidenceWriter::wait);
	ClassDB::bind_method(D_METHOD("set_redactor", "redactor"), &GubbinsEvidenceWriter::set_redactor);
	ClassDB::bind_method(D_METHOD("get_redactor"), &GubbinsEvidenceWriter::get_redactor);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "redactor", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsRedactor",
						 godot::PROPERTY_USAGE_NONE),
			"set_redactor", "get_redactor");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_WRITTEN, PropertyInfo(Variant::STRING, "file_name"),
			PropertyInfo(Variant::INT, "error")));
}

GubbinsEvidenceWriter::GubbinsEvidenceWriter() = default;

GubbinsEvidenceWriter::~GubbinsEvidenceWriter() {
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	for (const std::unique_ptr<Job> &job : jobs_) {
		pool->wait_for_task_completion(job->task);
	}
}

godot::String GubbinsEvidenceWriter::write(const godot::Ref<GubbinsEvidence> &evidence) {
	if (!GubbinsModules::is_active(GUIDE_MODULE) || evidence.is_null() || evidence->get_finding().is_null()) {
		return godot::String();
	}
	godot::Ref<GubbinsRedactor> redactor = redactor_;
	if (redactor.is_null()) {
		if (game_redactor_.is_null()) {
			game_redactor_ = GubbinsRedactor::for_this_game();
		}
		redactor = game_redactor_;
	}

	auto job = std::make_unique<Job>();
	job->writer_id = get_instance_id();
	job->serial = ++last_serial_;
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	job->folder = settings->globalize_path(FOLDER);
	const godot::String stem = file_safe(evidence->get_finding()->get_rule_id()) + "-" + file_time();
	godot::String name = stem;
	for (int suffix = 2; godot::FileAccess::file_exists(godot::String(FOLDER).path_join(name + ".json")) ||
			 std::any_of(jobs_.begin(), jobs_.end(),
					 [&name](const std::unique_ptr<Job> &other) { return other->file_name == name + ".json"; });
			++suffix) {
		name = stem + godot::String("-") + godot::String::num_int64(suffix);
	}
	job->file_name = name + ".json";
	job->json_path = job->folder.path_join(job->file_name);
	job->csv_path = job->folder.path_join(name + ".csv");
	evidence->set_evidence_file(job->file_name);
	job->bundle = evidence->to_dictionary();
	job->bundle["frames_file"] = name + ".csv";
	job->redactor = redactor->rules();

	// The frame history, only where the sampler is on already: holding it once more turns nothing on or off.
	const godot::Ref<GubbinsProbes> probes = GubbinsProbes::get_shared();
	if (probes.is_valid() && probes->is_sampler_on()) {
		const godot::Ref<GubbinsSampler> sampler = probes->acquire_sampler();
		for (std::size_t part = 0; part < CSV_PARTS.size(); ++part) {
			const logic::FixedRing &history = sampler->history(CSV_PARTS[part]);
			job->parts[part].resize(history.count());
			history.copy_to(job->parts[part].data());
		}
		probes->release_sampler();
	}

	Job *running = job.get();
	jobs_.push_back(std::move(job));
	running->task = godot::WorkerThreadPool::get_singleton()->add_native_task(&GubbinsEvidenceWriter::write_job,
			running, false, "godotGubbins evidence bundle");
	return running->file_name;
}

void GubbinsEvidenceWriter::write_job(void *data) {
	Job &job = *static_cast<Job *>(data);
	godot::Error error = godot::DirAccess::make_dir_recursive_absolute(job.folder);
	if (error == godot::ERR_ALREADY_EXISTS) {
		error = godot::OK;
	}
	if (error == godot::OK) {
		error = write_text(job.json_path,
				job.redactor.redact(utf8_of(godot::JSON::stringify(job.bundle, "\t", false))).text);
	}
	if (error == godot::OK) {
		std::string csv(CSV_HEADING);
		std::size_t rows = 0;
		for (const std::vector<float> &part : job.parts) {
			rows = std::max(rows, part.size());
		}
		std::array<char, 32> number{};
		for (std::size_t row = 0; row < rows; ++row) {
			csv += std::to_string(row);
			for (const std::vector<float> &part : job.parts) {
				csv += ',';
				const float value = row < part.size() ? part[row] : std::nanf("");
				if (std::isfinite(value)) {
					const std::to_chars_result written = std::to_chars(number.data(), number.data() + number.size(),
							value, std::chars_format::fixed, 3);
					csv.append(number.data(), written.ptr);
				}
			}
			csv += '\n';
		}
		error = write_text(job.csv_path, job.redactor.redact(csv).text);
	}
	job.error = error;
	// The job's last act: its `finish` names it, so it is announced however soon the main thread runs it, even before
	// the pool marks this task complete.
	callable_mp_static(&GubbinsEvidenceWriter::finish).bind(job.writer_id, job.serial).call_deferred();
}

void GubbinsEvidenceWriter::finish(uint64_t writer_id, uint64_t serial) {
	if (GubbinsEvidenceWriter *writer =
					godot::Object::cast_to<GubbinsEvidenceWriter>(godot::ObjectDB::get_instance(writer_id))) {
		writer->collect(serial);
	}
}

void GubbinsEvidenceWriter::wait() {
	collect(EVERY_JOB);
}

void GubbinsEvidenceWriter::collect(uint64_t serial) {
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	std::vector<std::pair<godot::String, godot::Error>> finished;
	for (auto job = jobs_.begin(); job != jobs_.end();) {
		if (serial != EVERY_JOB && (*job)->serial != serial) {
			++job;
			continue;
		}
		// A job named by its `finish` is at its last statement: this wait is the moment it takes to return.
		pool->wait_for_task_completion((*job)->task);
		finished.emplace_back((*job)->file_name, (*job)->error);
		job = jobs_.erase(job);
	}
	// The state first, then the signals, so a listener that writes again finds it whole.
	for (const auto &[name, error] : finished) {
		emit_signal(SIGNAL_WRITTEN, name, error);
	}
}

} // namespace gubbins
