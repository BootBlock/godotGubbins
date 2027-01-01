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

/// Whether a place without a value takes `text` as the path of a resource.
bool names_resource(const std::string &text);

/// The value `name` of `arguments`. Nothing for an absent one, and for one that no place takes.
AskedValue asked_value(const JsonObject &arguments, const char *name);

/// `asked` as a value of the type of `like`, the value that the place has now: a number, a truth value, a text, the
/// numbers of a vector or a colour, a colour as "#rrggbb", or the path of a resource, which it loads. A place without a
/// value takes `asked` as it is, but for the path of a resource. Null with the reason in `problem` where it does not fit.
godot::Variant fitted_value(const AskedValue &asked, const godot::Variant &like, std::string &problem);

using VariantPlace = logic::ChangePlace<godot::Variant>;

/// The property of a node, or a part of what it holds (`position:x`, `material_override:shader_parameter/speed`). Null
/// with the reason in `problem` where there is none, or where a field hides what the person typed.
std::unique_ptr<VariantPlace> property_place(const std::string &path, const std::string &property, std::string &problem);

/// A global shader parameter of the project.
struct GlobalParameter {
	std::unique_ptr<VariantPlace> place;
	/// What the project's settings give it as the game starts.
	godot::Variant start;
	/// Whether the undo gives it another value than that one.
	bool differs_from_start = false;
};
/// The global shader parameter `name`. The engine lets no running game read one, so `back` is what it gets at the undo.
/// Without a place and with the reason in `problem` where the project has none, or where `back` is missing or does not fit.
GlobalParameter global_parameter(const std::string &name, const AskedValue &back, std::string &problem);

} // namespace gubbins::remote
