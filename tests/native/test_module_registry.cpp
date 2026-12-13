// Pins the module registry. The regressions each catches: a module switched off that still runs, a module that runs
// without a module it needs (directly or through another), the order the modules are listed in deciding the answer,
// and a core that a project can switch off.
#include <doctest/doctest.h>

#include <array>
#include <set>
#include <string_view>

#include "core/logic/module_registry.h"

using gubbins::logic::ModuleInfo;
using gubbins::logic::ModuleRegistry;

namespace {

constexpr std::array<std::string_view, 1> NEEDS_CORE{ "core" };
constexpr std::array<std::string_view, 1> NEEDS_DIAGNOSE{ "diagnose" };
constexpr std::array<std::string_view, 1> NEEDS_MISSING{ "absent" };

// Listed with a module before the module it needs, so the answer cannot depend on the order.
const std::array<ModuleInfo, 5> MODULES{ {
		{ "guide", NEEDS_DIAGNOSE, true },
		{ "diagnose", NEEDS_CORE, true },
		{ "redline", NEEDS_CORE, true },
		{ "core", {}, false },
		{ "orphan", NEEDS_MISSING, true },
} };

ModuleRegistry resolved(const std::set<std::string_view> &off) {
	ModuleRegistry registry(MODULES);
	registry.resolve([&off](std::string_view name) { return !off.contains(name); });
	return registry;
}

} // namespace

TEST_CASE("every module runs when every switch is on, except one that needs a module not compiled in") {
	const ModuleRegistry registry = resolved({});
	CHECK(registry.active("core"));
	CHECK(registry.active("redline"));
	CHECK(registry.active("diagnose"));
	CHECK(registry.active("guide"));
	CHECK_FALSE(registry.active("orphan"));
	CHECK(registry.blocked_by("orphan") == "absent");
	CHECK_FALSE(registry.active("never compiled"));
}

TEST_CASE("a module switched off does not run, nor any module that needs it") {
	const ModuleRegistry registry = resolved({ "diagnose" });
	CHECK_FALSE(registry.active("diagnose"));
	CHECK(registry.blocked_by("diagnose").empty()); // its own switch, not a need
	CHECK_FALSE(registry.active("guide"));
	CHECK(registry.blocked_by("guide") == "diagnose");
	CHECK(registry.active("redline"));
}

TEST_CASE("the core cannot be switched off") {
	const ModuleRegistry registry = resolved({ "core" });
	CHECK(registry.active("core"));
	CHECK(registry.active("redline"));
}
