#include "modules/advisor/gubbins_rewrite_rule.h"

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/text.h"

namespace gubbins {

static_assert(static_cast<int>(advisor::Target::COUNT) == GubbinsRewriteRule::TARGET_NATIVE_CPP + 1);
static_assert(static_cast<int>(advisor::Step::COUNT) == GubbinsRewriteRule::STEP_ALGORITHM + 1);

void GubbinsRewriteBlocker::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_when", "when"), &GubbinsRewriteBlocker::set_when);
	ClassDB::bind_method(D_METHOD("get_when"), &GubbinsRewriteBlocker::get_when);
	ClassDB::bind_method(D_METHOD("set_reason", "reason"), &GubbinsRewriteBlocker::set_reason);
	ClassDB::bind_method(D_METHOD("get_reason"), &GubbinsRewriteBlocker::get_reason);
	ClassDB::bind_method(D_METHOD("set_engine_bound", "engine_bound"), &GubbinsRewriteBlocker::set_engine_bound);
	ClassDB::bind_method(D_METHOD("is_engine_bound"), &GubbinsRewriteBlocker::is_engine_bound);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "when", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_when", "get_when");
	ADD_PROPERTY(
			PropertyInfo(Variant::STRING, "reason", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_reason", "get_reason");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "engine_bound"), "set_engine_bound", "is_engine_bound");
}

void GubbinsRewriteRule::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_id", "id"), &GubbinsRewriteRule::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &GubbinsRewriteRule::get_id);
	ClassDB::bind_method(D_METHOD("set_version", "version"), &GubbinsRewriteRule::set_version);
	ClassDB::bind_method(D_METHOD("get_version"), &GubbinsRewriteRule::get_version);
	ClassDB::bind_method(D_METHOD("set_title", "key"), &GubbinsRewriteRule::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &GubbinsRewriteRule::get_title);
	ClassDB::bind_method(D_METHOD("set_target", "target"), &GubbinsRewriteRule::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &GubbinsRewriteRule::get_target);
	ClassDB::bind_method(D_METHOD("set_step", "step"), &GubbinsRewriteRule::set_step);
	ClassDB::bind_method(D_METHOD("get_step"), &GubbinsRewriteRule::get_step);
	ClassDB::bind_method(D_METHOD("set_renderers", "renderers"), &GubbinsRewriteRule::set_renderers);
	ClassDB::bind_method(D_METHOD("get_renderers"), &GubbinsRewriteRule::get_renderers);
	ClassDB::bind_method(D_METHOD("set_renderer_reason", "reason"), &GubbinsRewriteRule::set_renderer_reason);
	ClassDB::bind_method(D_METHOD("get_renderer_reason"), &GubbinsRewriteRule::get_renderer_reason);
	ClassDB::bind_method(D_METHOD("set_when", "when"), &GubbinsRewriteRule::set_when);
	ClassDB::bind_method(D_METHOD("get_when"), &GubbinsRewriteRule::get_when);
	ClassDB::bind_method(D_METHOD("set_confidence", "confidence"), &GubbinsRewriteRule::set_confidence);
	ClassDB::bind_method(D_METHOD("get_confidence"), &GubbinsRewriteRule::get_confidence);
	ClassDB::bind_method(D_METHOD("set_blockers", "blockers"), &GubbinsRewriteRule::set_blockers);
	ClassDB::bind_method(D_METHOD("get_blockers"), &GubbinsRewriteRule::get_blockers);
	ClassDB::bind_method(D_METHOD("set_not_held_reason", "reason"), &GubbinsRewriteRule::set_not_held_reason);
	ClassDB::bind_method(D_METHOD("get_not_held_reason"), &GubbinsRewriteRule::get_not_held_reason);
	ClassDB::bind_method(D_METHOD("set_why", "why"), &GubbinsRewriteRule::set_why);
	ClassDB::bind_method(D_METHOD("get_why"), &GubbinsRewriteRule::get_why);
	ClassDB::bind_method(D_METHOD("set_gain_shape", "shape"), &GubbinsRewriteRule::set_gain_shape);
	ClassDB::bind_method(D_METHOD("get_gain_shape"), &GubbinsRewriteRule::get_gain_shape);
	ClassDB::bind_method(D_METHOD("set_guidance_id", "id"), &GubbinsRewriteRule::set_guidance_id);
	ClassDB::bind_method(D_METHOD("get_guidance_id"), &GubbinsRewriteRule::get_guidance_id);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &GubbinsRewriteRule::set_enabled);
	ClassDB::bind_method(D_METHOD("get_enabled"), &GubbinsRewriteRule::get_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "version", godot::PROPERTY_HINT_RANGE, "1,1000"), "set_version",
			"get_version");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "target", godot::PROPERTY_HINT_ENUM,
						 "Do less work,Script fix,GPU compute,GPU vertex,GPU fragment,Native C++"),
			"set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "step", godot::PROPERTY_HINT_ENUM,
						 "None,Cadence,Visibility,Evaluate when drawn,Cache,Typing,Caching,Fewer engine calls,Server API,"
						 "Worker thread,Algorithm"),
			"set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "renderers"), "set_renderers", "get_renderers");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "renderer_reason", godot::PROPERTY_HINT_MULTILINE_TEXT),
			"set_renderer_reason", "get_renderer_reason");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "when", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_when", "get_when");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "confidence", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_confidence",
			"get_confidence");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "blockers", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsRewriteBlocker"),
			"set_blockers", "get_blockers");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "not_held_reason", godot::PROPERTY_HINT_MULTILINE_TEXT),
			"set_not_held_reason", "get_not_held_reason");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "why", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_why", "get_why");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "gain_shape"), "set_gain_shape", "get_gain_shape");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "guidance_id"), "set_guidance_id", "get_guidance_id");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "get_enabled");

	BIND_ENUM_CONSTANT(TARGET_DO_LESS_WORK);
	BIND_ENUM_CONSTANT(TARGET_SCRIPT_FIX);
	BIND_ENUM_CONSTANT(TARGET_GPU_COMPUTE);
	BIND_ENUM_CONSTANT(TARGET_GPU_VERTEX);
	BIND_ENUM_CONSTANT(TARGET_GPU_FRAGMENT);
	BIND_ENUM_CONSTANT(TARGET_NATIVE_CPP);
	BIND_ENUM_CONSTANT(STEP_NONE);
	BIND_ENUM_CONSTANT(STEP_CADENCE);
	BIND_ENUM_CONSTANT(STEP_VISIBILITY);
	BIND_ENUM_CONSTANT(STEP_EVALUATE_WHEN_DRAWN);
	BIND_ENUM_CONSTANT(STEP_CACHE);
	BIND_ENUM_CONSTANT(STEP_TYPING);
	BIND_ENUM_CONSTANT(STEP_CACHING);
	BIND_ENUM_CONSTANT(STEP_FEWER_ENGINE_CALLS);
	BIND_ENUM_CONSTANT(STEP_SERVER_API);
	BIND_ENUM_CONSTANT(STEP_WORKER_THREAD);
	BIND_ENUM_CONSTANT(STEP_ALGORITHM);
}

void GubbinsRewriteRule::set_target(Target target) {
	ERR_FAIL_COND_MSG(target < TARGET_DO_LESS_WORK || target > TARGET_NATIVE_CPP,
			"GubbinsRewriteRule: there is no such target.");
	target_ = target;
}

void GubbinsRewriteRule::set_step(Step step) {
	ERR_FAIL_COND_MSG(step < STEP_NONE || step > STEP_ALGORITHM, "GubbinsRewriteRule: there is no such step.");
	step_ = step;
}

advisor::RewriteRuleSpec GubbinsRewriteRule::to_spec() const {
	advisor::RewriteRuleSpec spec;
	spec.id = utf8_of(id_);
	spec.title = utf8_of(godot::String(title_));
	spec.target = static_cast<advisor::Target>(target_);
	spec.step = static_cast<advisor::Step>(step_);
	spec.enabled = enabled_;
	spec.targets.renderers = strings_of(renderers_);
	spec.renderer_reason = utf8_of(renderer_reason_);
	spec.when = utf8_of(when_);
	spec.confidence = utf8_of(confidence_);
	spec.not_held_reason = utf8_of(not_held_reason_);
	spec.why = utf8_of(why_);
	spec.gain_shape = utf8_of(gain_shape_);
	spec.guidance_id = utf8_of(godot::String(guidance_id_));
	for (int64_t index = 0; index < blockers_.size(); ++index) {
		const godot::Ref<GubbinsRewriteBlocker> blocker = blockers_[index];
		if (blocker.is_valid()) {
			spec.blockers.push_back(
					{ utf8_of(blocker->get_when()), utf8_of(blocker->get_reason()), blocker->is_engine_bound() });
		}
	}
	return spec;
}

} // namespace gubbins
