#include "modules/diagnose/gubbins_rule.h"

#include <string>
#include <vector>

#include <godot_cpp/core/class_db.hpp>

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

} // namespace

static_assert(static_cast<int>(diagnose::Severity::INFO) == GubbinsRule::SEVERITY_INFO);
static_assert(static_cast<int>(diagnose::Severity::WARNING) == GubbinsRule::SEVERITY_WARNING);
static_assert(static_cast<int>(diagnose::Severity::CRITICAL) == GubbinsRule::SEVERITY_CRITICAL);

void GubbinsRule::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_id", "id"), &GubbinsRule::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &GubbinsRule::get_id);
	ClassDB::bind_method(D_METHOD("set_version", "version"), &GubbinsRule::set_version);
	ClassDB::bind_method(D_METHOD("get_version"), &GubbinsRule::get_version);
	ClassDB::bind_method(D_METHOD("set_title", "key"), &GubbinsRule::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &GubbinsRule::get_title);
	ClassDB::bind_method(D_METHOD("set_area", "area"), &GubbinsRule::set_area);
	ClassDB::bind_method(D_METHOD("get_area"), &GubbinsRule::get_area);
	ClassDB::bind_method(D_METHOD("set_renderers", "renderers"), &GubbinsRule::set_renderers);
	ClassDB::bind_method(D_METHOD("get_renderers"), &GubbinsRule::get_renderers);
	ClassDB::bind_method(D_METHOD("set_platforms", "platforms"), &GubbinsRule::set_platforms);
	ClassDB::bind_method(D_METHOD("get_platforms"), &GubbinsRule::get_platforms);
	ClassDB::bind_method(D_METHOD("set_min_engine", "version"), &GubbinsRule::set_min_engine);
	ClassDB::bind_method(D_METHOD("get_min_engine"), &GubbinsRule::get_min_engine);
	ClassDB::bind_method(D_METHOD("set_max_engine", "version"), &GubbinsRule::set_max_engine);
	ClassDB::bind_method(D_METHOD("get_max_engine"), &GubbinsRule::get_max_engine);
	ClassDB::bind_method(D_METHOD("set_trigger", "trigger"), &GubbinsRule::set_trigger);
	ClassDB::bind_method(D_METHOD("get_trigger"), &GubbinsRule::get_trigger);
	ClassDB::bind_method(D_METHOD("set_severity", "severity"), &GubbinsRule::set_severity);
	ClassDB::bind_method(D_METHOD("get_severity"), &GubbinsRule::get_severity);
	ClassDB::bind_method(D_METHOD("set_cost", "cost"), &GubbinsRule::set_cost);
	ClassDB::bind_method(D_METHOD("get_cost"), &GubbinsRule::get_cost);
	ClassDB::bind_method(D_METHOD("set_evidence", "evidence"), &GubbinsRule::set_evidence);
	ClassDB::bind_method(D_METHOD("get_evidence"), &GubbinsRule::get_evidence);
	ClassDB::bind_method(D_METHOD("set_guidance_id", "id"), &GubbinsRule::set_guidance_id);
	ClassDB::bind_method(D_METHOD("get_guidance_id"), &GubbinsRule::get_guidance_id);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &GubbinsRule::set_enabled);
	ClassDB::bind_method(D_METHOD("get_enabled"), &GubbinsRule::get_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "version", godot::PROPERTY_HINT_RANGE, "1,1000"), "set_version",
			"get_version");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "area"), "set_area", "get_area");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "renderers"), "set_renderers", "get_renderers");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "platforms"), "set_platforms", "get_platforms");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "min_engine"), "set_min_engine", "get_min_engine");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "max_engine"), "set_max_engine", "get_max_engine");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "trigger", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_trigger",
			"get_trigger");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "severity", godot::PROPERTY_HINT_ENUM, "Info,Warning,Critical"),
			"set_severity", "get_severity");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "cost", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_cost",
			"get_cost");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "evidence"), "set_evidence", "get_evidence");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "guidance_id"), "set_guidance_id", "get_guidance_id");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "get_enabled");

	BIND_ENUM_CONSTANT(SEVERITY_INFO);
	BIND_ENUM_CONSTANT(SEVERITY_WARNING);
	BIND_ENUM_CONSTANT(SEVERITY_CRITICAL);
}

diagnose::RuleSpec GubbinsRule::to_spec() const {
	diagnose::RuleSpec spec;
	spec.id = utf8_of(id_);
	spec.severity = static_cast<diagnose::Severity>(severity_);
	spec.enabled = enabled_;
	spec.trigger = utf8_of(trigger_);
	spec.cost = utf8_of(cost_);
	spec.evidence = strings_of(evidence_);
	spec.targets.renderers = strings_of(renderers_);
	spec.targets.platforms = strings_of(platforms_);
	spec.targets.min_engine = utf8_of(min_engine_);
	spec.targets.max_engine = utf8_of(max_engine_);
	return spec;
}

} // namespace gubbins
