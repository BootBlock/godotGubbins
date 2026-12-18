#include "modules/guide/gubbins_guidance.h"

#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

void GubbinsGuidanceFix::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_action", "action"), &GubbinsGuidanceFix::set_action);
	ClassDB::bind_method(D_METHOD("get_action"), &GubbinsGuidanceFix::get_action);
	ClassDB::bind_method(D_METHOD("set_trade_off", "trade_off"), &GubbinsGuidanceFix::set_trade_off);
	ClassDB::bind_method(D_METHOD("get_trade_off"), &GubbinsGuidanceFix::get_trade_off);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "action", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_action",
			"get_action");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "trade_off", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_trade_off",
			"get_trade_off");
}

void GubbinsGuidanceLink::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_title", "title"), &GubbinsGuidanceLink::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &GubbinsGuidanceLink::get_title);
	ClassDB::bind_method(D_METHOD("set_url", "url"), &GubbinsGuidanceLink::set_url);
	ClassDB::bind_method(D_METHOD("get_url"), &GubbinsGuidanceLink::get_url);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "url"), "set_url", "get_url");
}

void GubbinsGuidance::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_id", "id"), &GubbinsGuidance::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &GubbinsGuidance::get_id);
	ClassDB::bind_method(D_METHOD("set_title", "title"), &GubbinsGuidance::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &GubbinsGuidance::get_title);
	ClassDB::bind_method(D_METHOD("set_meaning", "meaning"), &GubbinsGuidance::set_meaning);
	ClassDB::bind_method(D_METHOD("get_meaning"), &GubbinsGuidance::get_meaning);
	ClassDB::bind_method(D_METHOD("set_causes", "causes"), &GubbinsGuidance::set_causes);
	ClassDB::bind_method(D_METHOD("get_causes"), &GubbinsGuidance::get_causes);
	ClassDB::bind_method(D_METHOD("set_first_checks", "checks"), &GubbinsGuidance::set_first_checks);
	ClassDB::bind_method(D_METHOD("get_first_checks"), &GubbinsGuidance::get_first_checks);
	ClassDB::bind_method(D_METHOD("set_fixes", "fixes"), &GubbinsGuidance::set_fixes);
	ClassDB::bind_method(D_METHOD("get_fixes"), &GubbinsGuidance::get_fixes);
	ClassDB::bind_method(D_METHOD("set_links", "links"), &GubbinsGuidance::set_links);
	ClassDB::bind_method(D_METHOD("get_links"), &GubbinsGuidance::get_links);
	ClassDB::bind_method(D_METHOD("set_verify", "verify"), &GubbinsGuidance::set_verify);
	ClassDB::bind_method(D_METHOD("get_verify"), &GubbinsGuidance::get_verify);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "meaning", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_meaning",
			"get_meaning");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "causes"), "set_causes", "get_causes");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "first_checks"), "set_first_checks", "get_first_checks");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "fixes", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsGuidanceFix"),
			"set_fixes", "get_fixes");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "links", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsGuidanceLink"),
			"set_links", "get_links");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "verify", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_verify",
			"get_verify");
}

} // namespace gubbins
