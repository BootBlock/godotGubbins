#include "modules/diagnose/rule_packs.h"

#include <algorithm>
#include <string>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/project_setting.h"
#include "core/text.h"

namespace gubbins {

namespace {

int version_part(const godot::Dictionary &info, const char *key) {
	return static_cast<int>(static_cast<int64_t>(info.get(key, 0)));
}

} // namespace

void declare_rule_settings() {
	declare_setting(PACKS_SETTING, godot::PackedStringArray(), false, godot::PROPERTY_HINT_TYPE_STRING,
			godot::String::num_int64(godot::Variant::STRING) + "/" + godot::String::num_int64(godot::PROPERTY_HINT_DIR) +
					":");
	declare_setting(OVERRIDES_SETTING, godot::Dictionary(), false);
}

godot::PackedStringArray configured_packs() {
	godot::PackedStringArray packs;
	packs.push_back(CORE_PACK);
	packs.append_array(godot::ProjectSettings::get_singleton()->get_setting(PACKS_SETTING, godot::PackedStringArray()));
	return packs;
}

CollectedRules collect_rules(const godot::PackedStringArray &packs) {
	CollectedRules collected;
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	for (const godot::String &pack : packs) {
		const godot::String folder = pack.trim_suffix("/");
		if (!godot::DirAccess::dir_exists_absolute(folder)) {
			if (folder != CORE_PACK) {
				collected.problems.push_back(diagnose::LoadProblem{ utf8_of(folder), "pack", 0,
						"the pack folder does not exist" });
			}
			continue;
		}
		// The loader's listing, which an exported game's remapped and converted resources keep.
		godot::PackedStringArray files = loader->list_directory(folder);
		files.sort();
		for (const godot::String &file : files) {
			if (file.ends_with("/") || !(file.ends_with(".tres") || file.ends_with(".res"))) {
				continue;
			}
			const godot::String path = folder.path_join(file);
			const godot::Ref<GubbinsRule> rule = loader->load(path);
			if (rule.is_null()) {
				collected.problems.push_back(
						diagnose::LoadProblem{ utf8_of(path), "pack", 0, "the file is not a GubbinsRule" });
				continue;
			}
			collected.rules.push_back(rule);
		}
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
