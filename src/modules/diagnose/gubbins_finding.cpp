#include "modules/diagnose/gubbins_finding.h"

#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

void GubbinsFinding::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("get_rule_id"), &GubbinsFinding::get_rule_id);
	ClassDB::bind_method(D_METHOD("get_rule"), &GubbinsFinding::get_rule);
	ClassDB::bind_method(D_METHOD("get_severity"), &GubbinsFinding::get_severity);
	ClassDB::bind_method(D_METHOD("get_cost_ms"), &GubbinsFinding::get_cost_ms);
	ClassDB::bind_method(D_METHOD("get_evidence"), &GubbinsFinding::get_evidence);
	ClassDB::bind_method(D_METHOD("get_raised_usec"), &GubbinsFinding::get_raised_usec);
	ClassDB::bind_method(D_METHOD("is_resolved"), &GubbinsFinding::is_resolved);
	ClassDB::bind_method(D_METHOD("get_resolved_usec"), &GubbinsFinding::get_resolved_usec);
}

godot::Ref<GubbinsFinding> GubbinsFinding::raised(const godot::String &rule_id, const godot::Ref<GubbinsRule> &rule,
		GubbinsRule::Severity severity, double cost_ms, const godot::Dictionary &evidence, int64_t raised_usec) {
	godot::Ref<GubbinsFinding> finding;
	finding.instantiate();
	finding->rule_id_ = rule_id;
	finding->rule_ = rule;
	finding->severity_ = severity;
	finding->cost_ms_ = cost_ms;
	finding->evidence_ = evidence;
	finding->raised_usec_ = raised_usec;
	return finding;
}

void GubbinsFinding::resolve(int64_t resolved_usec) {
	resolved_ = true;
	resolved_usec_ = resolved_usec;
}

} // namespace gubbins
