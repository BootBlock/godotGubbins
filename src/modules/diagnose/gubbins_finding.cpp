#include "modules/diagnose/gubbins_finding.h"

#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

void GubbinsFinding::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("get_number"), &GubbinsFinding::get_number);
	ClassDB::bind_method(D_METHOD("get_rule_id"), &GubbinsFinding::get_rule_id);
	ClassDB::bind_method(D_METHOD("get_rule"), &GubbinsFinding::get_rule);
	ClassDB::bind_method(D_METHOD("get_severity"), &GubbinsFinding::get_severity);
	ClassDB::bind_method(D_METHOD("get_cost_ms"), &GubbinsFinding::get_cost_ms);
	ClassDB::bind_method(D_METHOD("get_evidence"), &GubbinsFinding::get_evidence);
	ClassDB::bind_method(D_METHOD("get_raised_usec"), &GubbinsFinding::get_raised_usec);
	ClassDB::bind_method(D_METHOD("is_resolved"), &GubbinsFinding::is_resolved);
	ClassDB::bind_method(D_METHOD("get_resolved_usec"), &GubbinsFinding::get_resolved_usec);
	ClassDB::bind_method(D_METHOD("get_verdict"), &GubbinsFinding::get_verdict);
	ClassDB::bind_method(D_METHOD("get_places"), &GubbinsFinding::get_places);
	ClassDB::bind_method(D_METHOD("is_verified"), &GubbinsFinding::is_verified);
	ClassDB::bind_method(D_METHOD("get_verified_usec"), &GubbinsFinding::get_verified_usec);
}

godot::Ref<GubbinsFinding> GubbinsFinding::raised(const godot::String &rule_id, const godot::Ref<GubbinsRule> &rule,
		GubbinsRule::Severity severity, double cost_ms, const godot::Dictionary &evidence, const godot::String &verdict,
		const godot::PackedStringArray &places, int64_t raised_usec) {
	godot::Ref<GubbinsFinding> finding;
	finding.instantiate();
	// Findings are raised on the main thread only.
	static int64_t last_number = 0;
	finding->number_ = ++last_number;
	finding->rule_id_ = rule_id;
	finding->rule_ = rule;
	finding->severity_ = severity;
	finding->cost_ms_ = cost_ms;
	finding->evidence_ = evidence;
	finding->verdict_ = verdict;
	finding->places_ = places;
	finding->raised_usec_ = raised_usec;
	return finding;
}

void GubbinsFinding::resolve(int64_t resolved_usec) {
	resolved_ = true;
	resolved_usec_ = resolved_usec;
}

void GubbinsFinding::verify(int64_t verified_usec) {
	verified_ = true;
	verified_usec_ = verified_usec;
}

} // namespace gubbins
