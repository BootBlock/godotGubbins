#include "modules/remote/node_access.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/running_tree.h"
#include "core/text.h"

namespace gubbins::remote {

namespace {

/// The most children that a text names.
constexpr std::int32_t MOST_NAMED = 20;
/// The most places that a text gives for a name that is not at its path.
constexpr std::int64_t MOST_DEEPER = 3;

} // namespace

std::string path_text(const godot::Node &node) {
	return utf8_of(godot::String(node.get_path()));
}

godot::Node *find_node(const godot::NodePath &path) {
	const godot::SceneTree *tree = running_tree();
	const godot::Node *root = tree == nullptr ? nullptr : tree->get_root();
	if (root == nullptr) {
		return nullptr;
	}
	const godot::Node *scene = tree->get_current_scene();
	godot::Node *node = scene == nullptr ? nullptr : scene->get_node_or_null(path);
	return node == nullptr ? root->get_node_or_null(path) : node;
}

namespace {

/// Where nodes with the last name of `path` are, anywhere under `above`, or empty.
std::string deeper_text(const godot::Node &above, const std::string &path) {
	const std::string name = path.substr(path.rfind('/') + 1);
	// The search takes these two as a pattern, and no node has them in its name on purpose.
	if (name.empty() || name.find_first_of("*?") != std::string::npos) {
		return {};
	}
	const godot::TypedArray<godot::Node> found = above.find_children(string_of(name), "", true, false);
	std::string text;
	for (std::int64_t index = 0; index < std::min(found.size(), MOST_DEEPER); ++index) {
		text += (index == 0 ? " " + name + " is at " : ", ") + path_text(*godot::Object::cast_to<godot::Node>(found[index]));
	}
	return text.empty() ? text : text + (found.size() > MOST_DEEPER ? " and others." : ".");
}

} // namespace

godot::Node *node_at(const std::string &path, Answer &refusal) {
	const godot::SceneTree *tree = running_tree();
	godot::Node *root = tree == nullptr ? nullptr : tree->get_root();
	if (root == nullptr) {
		refusal = Answer::refusal(code::NOT_FOUND, "This game has no scene tree.");
		return nullptr;
	}
	godot::Node *scene = tree->get_current_scene();
	const auto find = [](std::string_view text) { return find_node(godot::NodePath(string_of(text))); };
	if (godot::Node *node = find(path)) {
		return node;
	}
	std::string_view above = path;
	godot::Node *nearest = nullptr;
	while (nearest == nullptr) {
		const std::size_t slash = above.rfind('/');
		if (slash == std::string_view::npos || slash == 0) {
			nearest = path.starts_with('/') || scene == nullptr ? root : scene;
		} else {
			above = above.substr(0, slash);
			nearest = find(above);
		}
	}
	std::string children;
	const std::int32_t count = nearest->get_child_count();
	for (std::int32_t index = 0; index < std::min(count, MOST_NAMED); ++index) {
		children += (index == 0 ? "" : ", ") + utf8_of(nearest->get_child(index)->get_name());
	}
	const std::string deeper = deeper_text(*nearest, path);
	refusal = Answer::refusal(code::NOT_FOUND,
			"No node is at " + path + ". The nearest is " + path_text(*nearest) +
					(count == 0 ? ", which has no children." : ", with the children " + children + (count > MOST_NAMED ? " and others." : ".")) + deeper);
	return nullptr;
}

bool is_hidden_entry(const godot::Variant &holder, const std::string &name) {
	const auto *field = godot::Object::cast_to<godot::LineEdit>(holder.get_type() == godot::Variant::OBJECT ? holder.get_validated_object() : nullptr);
	return field != nullptr && field->is_secret() && name == "text";
}

} // namespace gubbins::remote
