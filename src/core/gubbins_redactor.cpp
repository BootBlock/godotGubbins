#include "core/gubbins_redactor.h"

#include <string>
#include <vector>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/machine_names.h"
#include "core/text.h"

namespace gubbins {

void GubbinsRedactor::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsRedactor", D_METHOD("for_this_game"), &GubbinsRedactor::for_this_game);
	ClassDB::bind_method(D_METHOD("set_project_path", "path"), &GubbinsRedactor::set_project_path);
	ClassDB::bind_method(D_METHOD("get_project_path"), &GubbinsRedactor::get_project_path);
	ClassDB::bind_method(D_METHOD("set_user_path", "path"), &GubbinsRedactor::set_user_path);
	ClassDB::bind_method(D_METHOD("get_user_path"), &GubbinsRedactor::get_user_path);
	ClassDB::bind_method(D_METHOD("set_user_names", "names"), &GubbinsRedactor::set_user_names);
	ClassDB::bind_method(D_METHOD("get_user_names"), &GubbinsRedactor::get_user_names);
	ClassDB::bind_method(D_METHOD("set_host_names", "names"), &GubbinsRedactor::set_host_names);
	ClassDB::bind_method(D_METHOD("get_host_names"), &GubbinsRedactor::get_host_names);
	ClassDB::bind_method(D_METHOD("redact", "text"), &GubbinsRedactor::redact);
	ClassDB::bind_method(D_METHOD("get_counts"), &GubbinsRedactor::get_counts);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "project_path"), "set_project_path", "get_project_path");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "user_path"), "set_user_path", "get_user_path");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "user_names"), "set_user_names", "get_user_names");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "host_names"), "set_host_names", "get_host_names");
}

godot::Ref<GubbinsRedactor> GubbinsRedactor::for_this_game() {
	godot::Ref<GubbinsRedactor> redactor;
	redactor.instantiate();
	godot::OS *os = godot::OS::get_singleton();
	redactor->project_path_ = godot::ProjectSettings::get_singleton()->globalize_path("res://");
	redactor->user_path_ = os->get_user_data_dir();
	const logic::RedactionInputs names = machine_redaction_inputs();
	for (const std::string &name : names.user_names) {
		redactor->user_names_.push_back(string_of(name));
	}
	for (const std::string &name : names.host_names) {
		redactor->host_names_.push_back(string_of(name));
	}
	return redactor;
}

void GubbinsRedactor::set_project_path(const godot::String &path) {
	project_path_ = path;
	prepared_ = false;
}

void GubbinsRedactor::set_user_path(const godot::String &path) {
	user_path_ = path;
	prepared_ = false;
}

void GubbinsRedactor::set_user_names(const godot::PackedStringArray &names) {
	user_names_ = names;
	prepared_ = false;
}

void GubbinsRedactor::set_host_names(const godot::PackedStringArray &names) {
	host_names_ = names;
	prepared_ = false;
}

const logic::Redactor &GubbinsRedactor::rules() {
	if (!prepared_) {
		logic::RedactionInputs inputs;
		inputs.project_dir = utf8_of(project_path_);
		inputs.user_dir = utf8_of(user_path_);
		inputs.user_names = strings_of(user_names_);
		inputs.host_names = strings_of(host_names_);
		rules_ = logic::Redactor(inputs);
		prepared_ = true;
	}
	return rules_;
}

godot::String GubbinsRedactor::redact(const godot::String &text) {
	const logic::Redaction redaction = rules().redact(utf8_of(text));
	counts_ = counts_of(redaction.counts);
	return string_of(redaction.text);
}

godot::Dictionary GubbinsRedactor::counts_of(const logic::RedactionCounts &counts) {
	godot::Dictionary named;
	for (std::size_t kind = 0; kind < logic::REDACTION_KINDS; ++kind) {
		named[string_of(logic::redaction_kind_name(static_cast<logic::RedactionKind>(kind)))] =
				static_cast<int64_t>(counts[kind]);
	}
	return named;
}

} // namespace gubbins
