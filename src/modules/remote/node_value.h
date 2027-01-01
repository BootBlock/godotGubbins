#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "modules/remote/logic/value_record.h"

namespace gubbins::remote {

/// Takes `value` apart. Its kind is `NONE` for one that is no number and no row of numbers.
Reading take_apart(const godot::Variant &value);

/// What an agent can name in place of a value of `type`, which is no number.
std::string part_advice(const std::string &property, godot::Variant::Type type);

/// A value and the node that has it.
struct NodeValue {
	godot::NodePath path;
	/// `position:x` is the x of the position.
	std::vector<godot::StringName> names;
	godot::ObjectID node;
	/// Where the node was when it was found.
	std::string found_at;

	/// The value `property` of the node at `path`. The node is not looked for yet.
	static NodeValue named(const std::string &path, const std::string &property);

	/// Reads the property of `holder`. Nothing of the node is used after this, because a getter of the game may free it.
	godot::Variant read(const godot::Node *holder, bool &is_there) const {
		godot::Variant value(holder);
		is_there = true;
		for (std::size_t index = 0; is_there && index < names.size(); ++index) {
			value = value.get_named(names[index], is_there);
		}
		return value;
	}
	/// The node that was found, as long as it is in the tree.
	const godot::Node *known() const {
		const auto *found = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(node));
		return found != nullptr && found->is_inside_tree() ? found : nullptr;
	}
};

} // namespace gubbins::remote
