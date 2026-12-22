#include "modules/advisor/type_reader.h"

#include <algorithm>
#include <cstddef>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/project_setting.h"
#include "core/text.h"
#include "modules/advisor/advisor_settings.h"

namespace gubbins {

namespace {

constexpr const char *DRIVER = "res://addons/gubbins/advisor/read_types.gd";
/// What the driver script reads, and what it adds to the file's name for its answers.
constexpr const char *OPTION = "--gubbins-read-types=";
constexpr const char *ANSWERS = ".answers";
constexpr const char *LOG = ".log";

/// How often the process is looked at, and when it has had too long: a large project takes a while to start.
constexpr std::int64_t LOOK_USEC = 100'000;
constexpr std::int64_t MOST_USEC = 120'000'000;
/// How many answers are kept. Past them all go, since a script that was edited is never asked about again as it was.
constexpr std::size_t MOST_KEPT = 64;

} // namespace

TypeReader::~TypeReader() {
	cancel();
}

bool TypeReader::is_allowed() {
	return read_setting(READ_TYPES_SETTING, false);
}

bool TypeReader::can_ask() {
	const godot::OS *os = godot::OS::get_singleton();
	// Only an editor build has the analysis without a run, and these have no process to start.
	return is_allowed() && os->has_feature("editor") && !os->has_feature("mobile") &&
			!os->has_feature("web");
}

void TypeReader::ask(const std::vector<Question> &questions, std::int64_t now_usec) {
	if (process_ >= 0 || !can_ask()) {
		return;
	}
	asked_.clear();
	for (const Question &question : questions) {
		if (!question.copy.empty() && !answers_.contains(question) &&
				std::find(asked_.begin(), asked_.end(), question) == asked_.end()) {
			asked_.push_back(question);
		}
	}
	if (asked_.empty()) {
		return;
	}
	godot::Array written;
	for (const Question &question : asked_) {
		godot::Dictionary one;
		one["path"] = string_of(question.path);
		one["copy"] = string_of(question.copy);
		written.push_back(one);
	}
	godot::OS *os = godot::OS::get_singleton();
	// Two games of one project may ask at once.
	file_ = os->get_temp_dir().path_join(
			godot::String("gubbins_types_") + godot::String::num_int64(os->get_process_id()) + godot::String(".json"));
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(file_, godot::FileAccess::WRITE);
	if (file.is_null()) {
		asked_.clear();
		return;
	}
	file->store_string(godot::JSON::stringify(written));
	file->close();
	const godot::PackedStringArray arguments{ "--headless", "--path",
		godot::ProjectSettings::get_singleton()->globalize_path("res://"), "--log-file", file_ + godot::String(LOG),
		"--check-only", "--script", DRIVER, "--", godot::String(OPTION) + file_ };
	process_ = os->create_process(os->get_executable_path(), arguments);
	started_ = now_usec;
	looked_ = now_usec;
	if (process_ < 0) {
		clean_up();
	}
}

bool TypeReader::collect(std::int64_t now_usec) {
	if (process_ < 0) {
		return true;
	}
	if (now_usec - looked_ < LOOK_USEC) {
		return false;
	}
	looked_ = now_usec;
	if (godot::OS::get_singleton()->is_process_running(process_)) {
		if (now_usec - started_ < MOST_USEC) {
			return false;
		}
		godot::OS::get_singleton()->kill(process_);
	}
	process_ = -1;
	read_answers();
	clean_up();
	return true;
}

void TypeReader::cancel() {
	if (process_ >= 0) {
		godot::OS::get_singleton()->kill(process_);
		process_ = -1;
		clean_up();
	}
}

const TypeReader::Answer *TypeReader::answer_to(const Question &question) const {
	const auto found = answers_.find(question);
	return found != answers_.end() ? &found->second : nullptr;
}

void TypeReader::read_answers() {
	const godot::String path = file_ + godot::String(ANSWERS);
	godot::Array read;
	if (godot::FileAccess::file_exists(path)) {
		const godot::Variant parsed = godot::JSON::parse_string(godot::FileAccess::get_file_as_string(path));
		if (parsed.get_type() == godot::Variant::ARRAY) {
			read = parsed;
		}
	}
	if (answers_.size() + asked_.size() > MOST_KEPT) {
		answers_.clear();
	}
	// One that failed is not asked again: it would fail again, at the same cost.
	for (std::size_t index = 0; index < asked_.size(); ++index) {
		Answer &answer = answers_[asked_[index]];
		const auto place = static_cast<int64_t>(index);
		if (place < read.size() && read[place].get_type() == godot::Variant::ARRAY) {
			const godot::Array errors = read[place];
			for (int64_t error = 0; error < errors.size(); ++error) {
				answer.push_back(utf8_of(godot::String(errors[error])));
			}
		}
	}
}

void TypeReader::clean_up() {
	asked_.clear();
	for (const godot::String &path : { file_, file_ + godot::String(ANSWERS), file_ + godot::String(LOG) }) {
		if (godot::FileAccess::file_exists(path)) {
			godot::DirAccess::remove_absolute(path);
		}
	}
	file_ = godot::String();
}

} // namespace gubbins
