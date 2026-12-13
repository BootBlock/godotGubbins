#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

namespace gubbins::logic {

/// A module compiled into the library: its name (as in `gubbins/modules/<name>/enabled`), the modules it needs, and
/// whether a project may switch it off (the core may not).
struct ModuleInfo {
	std::string_view name;
	std::span<const std::string_view> depends;
	bool switchable = true;
};

/// Which of the compiled modules run. A module runs when its own switch is on and every module it needs runs; one
/// that does not run creates nothing, connects nothing and costs nothing beyond its registered class names.
class ModuleRegistry {
public:
	explicit ModuleRegistry(std::span<const ModuleInfo> modules);

	/// Decides which modules run, reading each switchable module's switch through `switched_on`.
	void resolve(const std::function<bool(std::string_view)> &switched_on);

	/// Whether the module `name` runs (false for a module not compiled in).
	bool active(std::string_view name) const;

	/// Why the module `name` does not run: the module it needs that does not run or is not compiled in, or empty when it
	/// runs or its own switch is off.
	std::string_view blocked_by(std::string_view name) const;

private:
	std::size_t index_of(std::string_view name) const;

	std::span<const ModuleInfo> modules_;
	std::vector<bool> active_;
	std::vector<std::string_view> blocked_by_;
};

} // namespace gubbins::logic
