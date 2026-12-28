#pragma once

#include <string>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gubbins::remote {

/// `value` for an agent to read, with its strings marked for `finish_strings`. After that it is on one line, in about 400 characters at most. A longer one is cut, and its full length
/// follows. It reads only the part that it shows, so a list of a million values costs no more than a short one, and it
/// runs no script of the game. A value in a dictionary whose key names a secret is left out.
std::string value_text(const godot::Variant &value);

/// What `object` is: its class, with its path in the tree or its file where it has one.
std::string object_text(const godot::Object *object);

} // namespace gubbins::remote
