#pragma once

#include <memory>
#include <string>
#include <vector>

#include <godot_cpp/classes/resource.hpp>

#include "modules/remote/change_places.h"

namespace gubbins::remote {

/// A script or shader that the game has loaded, and the code that it gets.
struct LoadedCode {
	godot::Ref<godot::Resource> resource;
	godot::String wanted;
};

/// The code that the game has of `resource`, a script, a shader or an include of shaders.
godot::String code_of(const godot::Ref<godot::Resource> &resource);

/// The errors of the scripts of `files` with the code that they get, each tried as a copy that no object uses. Empty where
/// all load. Godot reads what they extend and name from the disk and not from the game, so the order does not matter.
std::string script_errors(const std::vector<LoadedCode> &files);

/// The place of the code of `files` together, as a `PackedStringArray` in their order. A write loads all of them in that
/// order or none: where one has an error, the game keeps the code that it had, and `problem` tells the error. The main
/// thread's.
std::unique_ptr<VariantPlace> code_place(const std::vector<LoadedCode> &files);

} // namespace gubbins::remote
