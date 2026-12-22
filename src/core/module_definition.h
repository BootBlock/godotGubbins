#pragma once

#include "core/logic/module_registry.h"

namespace gubbins {

/// What a module gives the library: its name and needs, and the calls that register its classes as the library loads
/// and let its shared state go as it unloads. Each module defines one, `gubbins_module_<name>`, in its own folder;
/// the build lists the modules compiled in (`gubbins_module_list.gen.h`).
struct ModuleDefinition {
	logic::ModuleInfo info;
	/// Registers the module's classes. Every compiled module's classes are registered, whether it runs or not, so a
	/// scene that names one still loads; a module that does not run does nothing with them.
	void (*register_classes)();
	/// Lets the module's shared state go (null for none). Called for every compiled module, whether it ran or not.
	void (*unload)();
	/// Starts what the module adds to the core while it runs (its family of figures, say), once the library has decided
	/// which modules run; never called for a module that does not run (null for none).
	void (*start)() = nullptr;
	/// Whether the module needs the library loaded at the engine's core level, before the engine makes the OpenXR instance
	/// (null: never). Asked as the library loads, before any level begins, so it may read the project's settings and no
	/// more.
	bool (*loads_early)() = nullptr;
	/// Starts what the module needs from the core level (null for none): called at that level, before `register_classes`,
	/// and only where its `loads_early` said so.
	void (*start_early)() = nullptr;
};

} // namespace gubbins

// Each compiled module's definition, declared from the build's list.
#define GUBBINS_MODULE(m_name) extern const gubbins::ModuleDefinition gubbins_module_##m_name;
#include "gubbins_module_list.gen.h"
#undef GUBBINS_MODULE
