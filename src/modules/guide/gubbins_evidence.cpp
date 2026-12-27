#include "modules/guide/gubbins_evidence.h"

#include <cmath>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_info.h"
#include "core/run_environment.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"

namespace gubbins {

namespace {

/// `value`, or null where it is not measured: JSON has no NAN.
godot::Variant number_or_null(double value) {
	return std::isfinite(value) ? godot::Variant(value) : godot::Variant();
}

} // namespace

void GubbinsEvidence::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsEvidence", D_METHOD("gather", "finding"), &GubbinsEvidence::gather);
	ClassDB::bind_method(D_METHOD("set_finding", "finding"), &GubbinsEvidence::set_finding);
	ClassDB::bind_method(D_METHOD("get_finding"), &GubbinsEvidence::get_finding);
	ClassDB::bind_method(D_METHOD("set_engine", "engine"), &GubbinsEvidence::set_engine);
	ClassDB::bind_method(D_METHOD("get_engine"), &GubbinsEvidence::get_engine);
	ClassDB::bind_method(D_METHOD("set_renderer", "renderer"), &GubbinsEvidence::set_renderer);
	ClassDB::bind_method(D_METHOD("get_renderer"), &GubbinsEvidence::get_renderer);
	ClassDB::bind_method(D_METHOD("set_platform", "platform"), &GubbinsEvidence::set_platform);
	ClassDB::bind_method(D_METHOD("get_platform"), &GubbinsEvidence::get_platform);
	ClassDB::bind_method(D_METHOD("set_cpu", "cpu"), &GubbinsEvidence::set_cpu);
	ClassDB::bind_method(D_METHOD("get_cpu"), &GubbinsEvidence::get_cpu);
	ClassDB::bind_method(D_METHOD("set_gpu", "gpu"), &GubbinsEvidence::set_gpu);
	ClassDB::bind_method(D_METHOD("get_gpu"), &GubbinsEvidence::get_gpu);
	ClassDB::bind_method(D_METHOD("set_memory", "memory"), &GubbinsEvidence::set_memory);
	ClassDB::bind_method(D_METHOD("set_headset", "headset"), &GubbinsEvidence::set_headset);
	ClassDB::bind_method(D_METHOD("get_memory"), &GubbinsEvidence::get_memory);
	ClassDB::bind_method(D_METHOD("get_headset"), &GubbinsEvidence::get_headset);
	ClassDB::bind_method(D_METHOD("set_scene_path", "path"), &GubbinsEvidence::set_scene_path);
	ClassDB::bind_method(D_METHOD("get_scene_path"), &GubbinsEvidence::get_scene_path);
	ClassDB::bind_method(D_METHOD("set_node_paths", "paths"), &GubbinsEvidence::set_node_paths);
	ClassDB::bind_method(D_METHOD("get_node_paths"), &GubbinsEvidence::get_node_paths);
	ClassDB::bind_method(D_METHOD("set_evidence_file", "file"), &GubbinsEvidence::set_evidence_file);
	ClassDB::bind_method(D_METHOD("get_evidence_file"), &GubbinsEvidence::get_evidence_file);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &GubbinsEvidence::to_dictionary);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding",
						 godot::PROPERTY_USAGE_NONE),
			"set_finding", "get_finding");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "engine"), "set_engine", "get_engine");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "renderer"), "set_renderer", "get_renderer");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "platform"), "set_platform", "get_platform");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "cpu"), "set_cpu", "get_cpu");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "gpu"), "set_gpu", "get_gpu");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "memory"), "set_memory", "get_memory");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "headset"), "set_headset", "get_headset");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "scene_path"), "set_scene_path", "get_scene_path");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "node_paths"), "set_node_paths", "get_node_paths");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "evidence_file"), "set_evidence_file", "get_evidence_file");
}

godot::Ref<GubbinsEvidence> GubbinsEvidence::gather(const godot::Ref<GubbinsFinding> &finding) {
	godot::Ref<GubbinsEvidence> evidence;
	evidence.instantiate();
	evidence->gather_facts(finding);
	return evidence;
}

void GubbinsEvidence::gather_facts(const godot::Ref<GubbinsFinding> &finding) {
	finding_ = finding;
	const RunEnvironment environment = RunEnvironment::gather(*GubbinsHost::get_installed().ptr());
	engine_ = environment.engine;
	renderer_ = environment.renderer;
	platform_ = environment.platform;
	cpu_ = environment.cpu;
	gpu_ = environment.gpu;
	memory_ = environment.memory;
	headset_ = environment.headset;

	if (godot::SceneTree *tree = running_tree()) {
		if (godot::Node *scene = tree->get_current_scene()) {
			scene_path_ = scene->get_scene_file_path();
			node_paths_.push_back(godot::String(scene->get_path()));
		}
	}
}

godot::Dictionary GubbinsEvidence::to_dictionary() const {
	godot::Dictionary rule;
	godot::Dictionary finding;
	if (finding_.is_valid()) {
		rule["id"] = finding_->get_rule_id();
		rule["severity"] = string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding_->get_severity())));
		const godot::Ref<GubbinsRule> resource = finding_->get_rule();
		if (resource.is_valid()) {
			rule["version"] = resource->get_version();
			rule["title"] = resource->get_title();
			rule["area"] = resource->get_area();
			rule["trigger"] = resource->get_trigger();
			rule["cost"] = resource->get_cost();
			rule["guidance_id"] = resource->get_guidance_id();
		}
		finding["cost_ms"] = number_or_null(finding_->get_cost_ms());
		finding["verdict"] = finding_->get_verdict();
		finding["raised_usec"] = finding_->get_raised_usec();
		finding["resolved_usec"] = finding_->get_resolved_usec();
		finding["verified_usec"] = finding_->get_verified_usec();
		godot::Dictionary measured;
		const godot::Dictionary values = finding_->get_evidence();
		const godot::Array ids = values.keys();
		for (int64_t index = 0; index < ids.size(); ++index) {
			measured[ids[index]] = number_or_null(static_cast<double>(values[ids[index]]));
		}
		finding["evidence"] = measured;
		finding["places"] = finding_->get_places();
	}
	const RunEnvironment environment{ engine_, renderer_, platform_, cpu_, gpu_, memory_, headset_ };
	godot::Dictionary scene;
	scene["path"] = scene_path_;
	scene["nodes"] = node_paths_;

	godot::Dictionary bundle;
	bundle["suite_version"] = GubbinsInfo::get_version();
	bundle["rule"] = rule;
	bundle["finding"] = finding;
	bundle["environment"] = environment.to_dictionary();
	bundle["scene"] = scene;
	return bundle;
}

} // namespace gubbins
