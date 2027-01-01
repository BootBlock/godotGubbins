#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <godot_cpp/variant/variant.hpp>

#include "core/logic/change_journal.h"
#include "modules/remote/logic/json.h"

namespace gubbins::remote {

/// A value as an agent gives it, before it is known what the place takes.
using AskedValue = std::variant<std::monostate, bool, std::int64_t, double, std::string, std::vector<double>>;

/// The value `name` of `arguments`. Nothing for an absent one, and for one that no place takes.
AskedValue asked_value(const JsonObject &arguments, const char *name);

/// `asked` as a value of the type of `like`, the value that the place has now: a number, a truth value, a text, the
/// numbers of a vector or a colour, a colour as "#rrggbb", or the path of a resource, which it loads. A place without a
/// value takes `asked` as it is. Null with the reason in `problem` where it does not fit.
godot::Variant fitted_value(const AskedValue &asked, const godot::Variant &like, std::string &problem);

using VariantPlace = logic::ChangePlace<godot::Variant>;

/// The property of a node, or a part of what it holds (`position:x`, `material_override:shader_parameter/speed`). Null
/// with the reason in `problem` where there is none, or where a field hides what the person typed.
std::unique_ptr<VariantPlace> property_place(const std::string &path, const std::string &property, std::string &problem);

/// The global shader parameter `name`. The engine lets no running game read one, so `back` is what the game gets again,
/// and nobody sees whether the game writes it too.
std::unique_ptr<VariantPlace> global_parameter_place(const std::string &name, godot::Variant back);

} // namespace gubbins::remote
