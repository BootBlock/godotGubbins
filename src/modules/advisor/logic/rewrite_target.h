#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace gubbins::advisor {

/// What a rewrite rule advises. The steps are weighed before the ports. A pack stores the number, so a new target goes
/// last.
enum class Target : std::uint8_t {
	DO_LESS_WORK, ///< Run the path less, or for fewer objects.
	SCRIPT_FIX, ///< A cheaper way to write it in the same language.
	NATIVE_CPP, ///< C++ in a GDExtension.
	WORKER_THREAD, ///< The same loop, shared among the engine's worker threads.
	COMPUTE_SHADER, ///< A compute shader that writes what the drawing reads.
	VERTEX_SHADER, ///< A vertex shader that works out each instance as it is drawn.
	FRAGMENT_SHADER, ///< A fragment shader that works out each pixel as it is drawn.
	COUNT,
};

/// Which step of its target a rule advises; `NONE` for a port, which is one step.
enum class Step : std::uint8_t {
	NONE,
	// Do less work.
	CADENCE,
	VISIBILITY,
	EVALUATE_WHEN_DRAWN,
	CACHE,
	// Fix the script.
	TYPING,
	CACHING,
	FEWER_ENGINE_CALLS,
	SERVER_API,
	ALGORITHM,
	COUNT,
};

inline constexpr std::array<std::string_view, static_cast<std::size_t>(Target::COUNT)> TARGET_NAMES{ "do_less_work",
	"script_fix", "native_cpp", "worker_thread", "compute_shader", "vertex_shader", "fragment_shader" };

inline constexpr std::array<std::string_view, static_cast<std::size_t>(Step::COUNT)> STEP_NAMES{ "none", "cadence",
	"visibility", "evaluate_when_drawn", "cache", "typing", "caching", "fewer_engine_calls", "server_api",
	"algorithm" };

/// The target's name, which its prompt's template is named by: `native_cpp`.
constexpr std::string_view target_name(Target target) {
	return TARGET_NAMES[static_cast<std::size_t>(target)];
}

/// The target of that name, if there is one.
constexpr std::optional<Target> target_named(std::string_view name) {
	for (std::size_t index = 0; index < TARGET_NAMES.size(); ++index) {
		if (TARGET_NAMES[index] == name) {
			return static_cast<Target>(index);
		}
	}
	return std::nullopt;
}

constexpr std::string_view step_name(Step step) {
	return STEP_NAMES[static_cast<std::size_t>(step)];
}

/// Whether the target is a port: one that moves the path out of GDScript.
constexpr bool is_port(Target target) {
	return target >= Target::NATIVE_CPP && target < Target::COUNT;
}

/// Whether `step` is one of `target`'s: a port has none, and each other target its own.
constexpr bool is_step_of(Step step, Target target) {
	if (target == Target::DO_LESS_WORK) {
		return step >= Step::CADENCE && step <= Step::CACHE;
	}
	if (target == Target::SCRIPT_FIX) {
		return step >= Step::TYPING && step <= Step::ALGORITHM;
	}
	return step == Step::NONE;
}

} // namespace gubbins::advisor
