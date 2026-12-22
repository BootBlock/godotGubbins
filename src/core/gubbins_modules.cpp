#include "core/gubbins_modules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <optional>

#include <godot_cpp/core/class_db.hpp>

#include "core/project_setting.h"
#include "core/text.h"

namespace gubbins {

namespace {

// Every module compiled in, from the build's list.
#define GUBBINS_MODULE(m_name) &gubbins_module_##m_name,
const ModuleDefinition *const DEFINITIONS[] = {
#include "gubbins_module_list.gen.h"
};
#undef GUBBINS_MODULE

constexpr std::size_t MODULE_COUNT = std::size(DEFINITIONS);

std::array<logic::ModuleInfo, MODULE_COUNT> module_infos() {
	std::array<logic::ModuleInfo, MODULE_COUNT> infos{};
	for (std::size_t index = 0; index < MODULE_COUNT; ++index) {
		infos[index] = DEFINITIONS[index]->info;
	}
	return infos;
}

const std::array<logic::ModuleInfo, MODULE_COUNT> &infos() {
	static const std::array<logic::ModuleInfo, MODULE_COUNT> held = module_infos();
	return held;
}

bool asks_early(const ModuleDefinition *definition) {
	return definition->loads_early != nullptr && definition->loads_early();
}

/// The decision of which modules run, made as the library loads.
std::optional<logic::ModuleRegistry> &registry() {
	static std::optional<logic::ModuleRegistry> held;
	return held;
}

} // namespace

void GubbinsModules::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsModules", D_METHOD("is_enabled", "name"), &GubbinsModules::is_enabled);
	ClassDB::bind_static_method("GubbinsModules", D_METHOD("get_compiled"), &GubbinsModules::get_compiled);
	ClassDB::bind_static_method("GubbinsModules", D_METHOD("get_blocked_by", "name"), &GubbinsModules::get_blocked_by);
}

godot::String GubbinsModules::setting_of(std::string_view name) {
	return godot::String("gubbins/modules/") + string_of(name) + "/enabled";
}

bool GubbinsModules::is_active(std::string_view name) {
	return registry().has_value() && registry()->active(name);
}

bool GubbinsModules::is_enabled(const godot::String &name) {
	return is_active(utf8_of(name));
}

godot::PackedStringArray GubbinsModules::get_compiled() {
	godot::PackedStringArray names;
	for (const ModuleDefinition *definition : DEFINITIONS) {
		names.push_back(string_of(definition->info.name));
	}
	return names;
}

godot::String GubbinsModules::get_blocked_by(const godot::String &name) {
	if (!registry().has_value()) {
		return godot::String();
	}
	return string_of(registry()->blocked_by(utf8_of(name)));
}

bool GubbinsModules::loads_early() {
	return std::any_of(std::begin(DEFINITIONS), std::end(DEFINITIONS), &asks_early);
}

void GubbinsModules::start_early() {
	for (const ModuleDefinition *definition : DEFINITIONS) {
		if (asks_early(definition) && definition->start_early != nullptr) {
			definition->start_early();
		}
	}
}

void GubbinsModules::load() {
	for (const ModuleDefinition *definition : DEFINITIONS) {
		definition->register_classes();
		if (definition->info.switchable) {
			// On by default, kept as a project sets it, read as the library loads.
			declare_setting(setting_of(definition->info.name), true, true);
		}
	}
	registry().emplace(infos());
	registry()->resolve([](std::string_view name) { return read_setting(setting_of(name), true); });
	for (const ModuleDefinition *definition : DEFINITIONS) {
		if (definition->start != nullptr && registry()->active(definition->info.name)) {
			definition->start();
		}
	}
}

void GubbinsModules::unload() {
	for (std::size_t index = MODULE_COUNT; index-- > 0;) {
		if (DEFINITIONS[index]->unload != nullptr) {
			DEFINITIONS[index]->unload();
		}
	}
	registry().reset();
}

} // namespace gubbins
