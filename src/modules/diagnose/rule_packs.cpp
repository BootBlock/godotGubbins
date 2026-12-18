#include "modules/diagnose/rule_packs.h"

#include <algorithm>
#include <string>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/project_setting.h"
#include "core/resource_packs.h"
#include "core/text.h"

namespace gubbins {

namespace {

int version_part(const godot::Dictionary &info, const char *key) {
	return static_cast<int>(static_cast<int64_t>(info.get(key, 0)));
}

} // namespace

void declare_rule_settings() {
	declare_packs_setting(PACKS_SETTING);
	declare_setting(OVERRIDES_SETTING, godot::Dictionary(), false);
}

godot::PackedStringArray configured_packs() {
	return configured_packs(CORE_PACK, PACKS_SETTING);
}

CollectedRules collect_rules(const godot::PackedStringArray &packs) {
	PackContents contents = collect_pack(packs, CORE_PACK, GubbinsRule::get_class_static());
	CollectedRules collected;
	collected.rules.reserve(contents.resources.size());
	for (const godot::Ref<godot::Resource> &resource : contents.resources) {
		collected.rules.push_back(resource);
	}
	for (const PackProblem &problem : contents.problems) {
		collected.problems.push_back(diagnose::LoadProblem{ utf8_of(problem.path), "pack", 0, problem.reason });
	}
	return collected;
}

diagnose::RuleOverrides configured_overrides(std::vector<diagnose::LoadProblem> &problems) {
	diagnose::RuleOverrides overrides;
	const godot::Dictionary setting =
			godot::ProjectSettings::get_singleton()->get_setting(OVERRIDES_SETTING, godot::Dictionary());
	const godot::Array ids = setting.keys();
	for (int64_t index = 0; index < ids.size(); ++index) {
		const std::string id = utf8_of(godot::String(ids[index]));
		const std::string value = utf8_of(godot::String(setting[ids[index]]).strip_edges().to_lower());
		const std::optional<diagnose::RuleOverride> parsed = diagnose::RuleOverride::parse(value);
		if (!parsed.has_value()) {
			problems.push_back(diagnose::LoadProblem{ id, "override", 0,
					"'" + value + "' is not off, on, info, warning or critical" });
			continue;
		}
		overrides.emplace_back(id, *parsed);
	}
	return overrides;
}

diagnose::Environment current_environment(const std::vector<godot::Ref<GubbinsRule>> &rules) {
	diagnose::Environment environment;
	environment.renderer = utf8_of(godot::RenderingServer::get_singleton()->get_current_rendering_method());
	const godot::Dictionary version = godot::Engine::get_singleton()->get_version_info();
	environment.engine = diagnose::EngineVersion{ version_part(version, "major"), version_part(version, "minor"),
		version_part(version, "patch") };
	godot::OS *os = godot::OS::get_singleton();
	for (const godot::Ref<GubbinsRule> &rule : rules) {
		for (const godot::String &platform : rule->get_platforms()) {
			const std::string tag = utf8_of(platform);
			if (std::find(environment.features.begin(), environment.features.end(), tag) ==
							environment.features.end() &&
					os->has_feature(platform)) {
				environment.features.push_back(tag);
			}
		}
	}
	return environment;
}

} // namespace gubbins
