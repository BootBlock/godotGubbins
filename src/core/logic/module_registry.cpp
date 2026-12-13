#include "core/logic/module_registry.h"

namespace gubbins::logic {

namespace {

constexpr std::size_t NOT_FOUND = static_cast<std::size_t>(-1);

} // namespace

ModuleRegistry::ModuleRegistry(std::span<const ModuleInfo> modules) :
		modules_(modules), active_(modules.size(), false), blocked_by_(modules.size()) {}

std::size_t ModuleRegistry::index_of(std::string_view name) const {
	for (std::size_t index = 0; index < modules_.size(); ++index) {
		if (modules_[index].name == name) {
			return index;
		}
	}
	return NOT_FOUND;
}

void ModuleRegistry::resolve(const std::function<bool(std::string_view)> &switched_on) {
	for (std::size_t index = 0; index < modules_.size(); ++index) {
		active_[index] = !modules_[index].switchable || switched_on(modules_[index].name);
		blocked_by_[index] = {};
	}
	// A module that needs one that does not run stops too; repeat until nothing changes, so the order the modules are
	// listed in never matters.
	for (bool changed = true; changed;) {
		changed = false;
		for (std::size_t index = 0; index < modules_.size(); ++index) {
			if (!active_[index]) {
				continue;
			}
			for (const std::string_view needed : modules_[index].depends) {
				const std::size_t needed_index = index_of(needed);
				if (needed_index == NOT_FOUND || !active_[needed_index]) {
					active_[index] = false;
					blocked_by_[index] = needed;
					changed = true;
					break;
				}
			}
		}
	}
}

bool ModuleRegistry::active(std::string_view name) const {
	const std::size_t index = index_of(name);
	return index != NOT_FOUND && active_[index];
}

std::string_view ModuleRegistry::blocked_by(std::string_view name) const {
	const std::size_t index = index_of(name);
	return index != NOT_FOUND ? blocked_by_[index] : std::string_view{};
}

} // namespace gubbins::logic
