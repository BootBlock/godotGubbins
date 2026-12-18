#include "modules/guide/gubbins_evidence.h"

#include <cmath>
#include <optional>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/gubbins_info.h"
#include "core/gubbins_machine_memory.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/logic/hardware_class.h"

namespace gubbins {

namespace {

/// `value`, or null where it is not measured: JSON has no NAN.
godot::Variant number_or_null(double value) {
	return std::isfinite(value) ? godot::Variant(value) : godot::Variant();
}

godot::String version_text(const godot::Dictionary &info) {
	return godot::String::num_int64(info.get("major", 0)) + "." + godot::String::num_int64(info.get("minor", 0)) + "." +
			godot::String::num_int64(info.get("patch", 0)) + " (" + godot::String(info.get("status", "")) + ")";
}

/// Whether the graphics adapter is integrated: the figure catalogue's own reading (`gpu_integrated`), or nothing where
/// the adapter does not say.
std::optional<bool> integrated_gpu(const GubbinsHost &host) {
	const std::optional<Figure> figure = resolve_figure("gpu_integrated", host);
	if (!figure.has_value()) {
		return std::nullopt;
	}
	const double value = read_figure(*figure, FigureContext{});
	if (std::isnan(value)) {
		return std::nullopt;
	}
	return value != 0.0;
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
	ClassDB::bind_method(D_METHOD("get_memory"), &GubbinsEvidence::get_memory);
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
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "scene_path"), "set_scene_path", "get_scene_path");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "node_paths"), "set_node_paths", "get_node_paths");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "evidence_file"), "set_evidence_file", "get_evidence_file");
}

godot::Ref<GubbinsEvidence> GubbinsEvidence::gather(const godot::Ref<GubbinsFinding> &finding) {
	godot::Ref<GubbinsEvidence> evidence;
	evidence.instantiate();
	evidence->finding_ = finding;
	godot::Engine *engine = godot::Engine::get_singleton();
	godot::OS *os = godot::OS::get_singleton();
	godot::RenderingServer *rendering = godot::RenderingServer::get_singleton();
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();

	evidence->engine_ = "Godot " + version_text(engine->get_version_info());
	evidence->renderer_ = rendering->get_current_rendering_method();
	evidence->platform_ = os->get_name() + ", " + engine->get_architecture_name();
	evidence->cpu_ = string_of(guide::hardware_vendor(utf8_of(os->get_processor_name()))) + ", " +
			godot::String::num_int64(os->get_processor_count()) + " " + host->translate("logical cores");
	const std::optional<bool> integrated = integrated_gpu(*host.ptr());
	evidence->gpu_ = string_of(guide::hardware_vendor(utf8_of(rendering->get_video_adapter_vendor())));
	if (integrated.has_value()) {
		evidence->gpu_ += ", " + host->translate(*integrated ? "integrated" : "discrete");
	}
	int64_t physical = GubbinsMachineMemory::physical_bytes();
	if (physical == GubbinsMachineMemory::UNKNOWN) {
		physical = GubbinsMachineMemory::physical_now();
	}
	const std::optional<int> tier = guide::memory_tier_gib(physical);
	evidence->memory_ = tier.has_value() ? godot::String::num_int64(*tier) + " " + host->translate("GiB class") :
										   host->translate("unknown");

	if (godot::SceneTree *tree = running_tree()) {
		if (godot::Node *scene = tree->get_current_scene()) {
			evidence->scene_path_ = scene->get_scene_file_path();
			evidence->node_paths_.push_back(godot::String(scene->get_path()));
		}
	}
	return evidence;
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
	}
	godot::Dictionary environment;
	environment["engine"] = engine_;
	environment["renderer"] = renderer_;
	environment["platform"] = platform_;
	environment["cpu"] = cpu_;
	environment["gpu"] = gpu_;
	environment["memory"] = memory_;
	godot::Dictionary scene;
	scene["path"] = scene_path_;
	scene["nodes"] = node_paths_;

	godot::Dictionary bundle;
	bundle["suite_version"] = GubbinsInfo::get_version();
	bundle["rule"] = rule;
	bundle["finding"] = finding;
	bundle["environment"] = environment;
	bundle["scene"] = scene;
	return bundle;
}

} // namespace gubbins
