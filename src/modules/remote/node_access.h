#pragma once

#include <string>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

std::string path_text(const godot::Node &node);

/// The node at `path`: from the root for a path that starts with "/", else from the current scene or the root. Null where
/// there is none.
godot::Node *find_node(const godot::NodePath &path);
/// The same, with a refusal that names the nearest node there is.
godot::Node *node_at(const std::string &path, Answer &refusal);

/// Whether `name` of `holder` is what the person typed into a field that hides it.
bool is_hidden_entry(const godot::Variant &holder, const std::string &name);

} // namespace gubbins::remote
