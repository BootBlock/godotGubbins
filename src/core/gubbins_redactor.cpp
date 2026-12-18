#include "core/gubbins_redactor.h"

#include <initializer_list>
#include <string>
#include <vector>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/machine_names.h"
#include "core/text.h"

namespace gubbins {

namespace {

std::vector<std::string> strings_of(const godot::PackedStringArray &list) {
	std::vector<std::string> strings;
	strings.reserve(static_cast<std::size_t>(list.size()));
	for (const godot::String &item : list) {
		strings.push_back(utf8_of(item));
	}
	return strings;
}

/// Adds `name` to `names`, unless it is empty or there already.
void add_name(godot::PackedStringArray &names, const godot::String &name) {
	if (!name.is_empty() && !names.has(name)) {
		names.push_back(name);
	}
}

/// Adds the environment variable `name`'s value to `names`, when it has one.
void add_environment(godot::PackedStringArray &names, const char *name) {
	add_name(names, godot::OS::get_singleton()->get_environment(name).strip_edges());
}

} // namespace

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
	godot::PackedStringArray users;
	add_environment(users, "USERNAME");
	add_environment(users, "USER");
	add_environment(users, "LOGNAME");
	// The home folder's own name: on most machines the account's, and the one a path shows.
	for (const char *home : { "USERPROFILE", "HOME" }) {
		add_name(users, os->get_environment(home).replace("\\", "/").trim_suffix("/").get_file());
	}
	// The machine's names from the system itself, which a desktop launch's environment often lacks, then the
	// environment's.
	godot::PackedStringArray hosts;
	for (const std::string &name : machine_host_names()) {
		add_name(hosts, string_of(name));
	}
	add_environment(hosts, "COMPUTERNAME");
	add_environment(hosts, "HOSTNAME");
	add_environment(hosts, "HOST");
	redactor->user_names_ = users;
	redactor->host_names_ = hosts;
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
