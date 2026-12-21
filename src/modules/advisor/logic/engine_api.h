#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace gubbins::advisor {

// What the engine's classes have, from Godot 4.8's API file: the one authority of the static read for what a call of a
// name reaches. The virtual methods are left out, since a script writes those itself.

/// Whether any class of the engine has a method of this name: `add_child`, `body_get_state`. The name alone does not
/// say that a call is the engine's: scripts have an `update` and a `step` of their own.
bool is_engine_method(std::string_view name);

/// Every such name, in order.
std::span<const char *const> engine_methods();

/// A class of the engine, by its place.
using EngineClass = std::uint32_t;

/// The class of that name, a singleton's too (`PhysicsServer3D`), or nothing.
std::optional<EngineClass> engine_class(std::string_view name);

/// Whether the class `of`, or one that it extends, has the method `name`.
bool engine_class_has(EngineClass of, std::string_view name);

/// What a method or a property gives.
struct EngineResult {
	EngineClass type = 0;
	/// Whether it is an array of them.
	bool elements = false;
};

/// The object that the method or the property `name` of the class `of` gives, or nothing where it gives none.
std::optional<EngineResult> engine_result(EngineClass of, std::string_view name);

} // namespace gubbins::advisor
