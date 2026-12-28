#include "modules/remote/inspect_calls.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/logic/secrets.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "core/tree_walk.h"
#include "modules/remote/logic/node_text.h"
#include "modules/remote/value_text.h"

namespace gubbins::remote {

namespace {

/// The nodes that one step of a walk looks at.
constexpr std::int64_t NODES_A_STEP = 16;
/// The most nodes of one answer.
constexpr std::size_t MOST_LISTED = 50'000;
constexpr std::int64_t MOST_DEPTH = 1'000;
/// The most children, and connections of one signal, that a text names.
constexpr std::int32_t MOST_NAMED = 20;

std::string path_text(const godot::Node &node) {
	return utf8_of(godot::String(node.get_path()));
}

godot::Ref<godot::Script> script_of(const godot::Object &object) {
	return object.get_script();
}

/// The node at `path`: from the root for a path that starts with "/", else from the current scene or the root. Null with
/// a refusal that names the nearest node there is.
godot::Node *node_at(const std::string &path, Answer &refusal) {
	const godot::SceneTree *tree = running_tree();
	godot::Node *root = tree == nullptr ? nullptr : tree->get_root();
	if (root == nullptr) {
		refusal = Answer::refusal(code::NOT_FOUND, "This game has no scene tree.");
		return nullptr;
	}
	godot::Node *scene = tree->get_current_scene();
	const auto find = [root, scene](std::string_view text) {
		const godot::NodePath wanted(string_of(text));
		godot::Node *node = scene == nullptr ? nullptr : scene->get_node_or_null(wanted);
		return node == nullptr ? root->get_node_or_null(wanted) : node;
	};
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
	refusal = Answer::refusal(code::NOT_FOUND,
			"No node is at " + path + ". The nearest is " + path_text(*nearest) +
					(count == 0 ? ", which has no children." : ", with the children " + children + (count > MOST_NAMED ? " and others." : ".")));
	return nullptr;
}

/// Lists the nodes under a path, or searches them.
class TreeWork : public Work {
public:
	TreeWork(std::string path, std::int64_t depth, std::optional<NodeSearch> search) :
			path_(std::move(path)), depth_(static_cast<std::int32_t>(depth)), search_(std::move(search)) {}

	Progress step() override {
		const std::int64_t frame = static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames());
		if (!has_begun_) {
			has_begun_ = true;
			first_frame_ = frame;
			const godot::Node *start = node_at(path_, refusal_);
			if (start == nullptr) {
				return Progress::DONE;
			}
			walk_.begin(godot::ObjectID(start->get_instance_id()), depth_);
			wanted_ = search_.has_value() ? godot::StringName(string_of(search_->what)) : godot::StringName();
		}
		const bool is_done = walk_.step(NODES_A_STEP, [this](const godot::Node &node) {
			look_at(node);
			return std::int64_t{ 0 };
		});
		if (!is_done && lines_.size() < MOST_LISTED) {
			return Progress::GOES_ON;
		}
		is_cut_ = !is_done;
		frames_ = frame - first_frame_ + 1;
		return Progress::DONE;
	}
	Answer answer() override {
		if (!refusal_.code.empty()) {
			return std::move(refusal_);
		}
		Answer answer;
		answer.fields = { { "nodes", static_cast<std::int64_t>(lines_.size()) }, { "looked_at", looked_at_ }, { "frames", frames_ }, { "is_cut", is_cut_ } };
		answer.long_text = lines_.entries();
		return answer;
	}

private:
	void look_at(const godot::Node &node) {
		++looked_at_;
		if (!search_.has_value()) {
			lines_.add(utf8_of(node.get_name()), kind_of(node), walk_.depth(), node.get_child_count(true));
		} else if (is_wanted(node)) {
			lines_.add(path_text(node), kind_of(node), 0, node.get_child_count(true));
		}
	}

	bool is_wanted(const godot::Node &node) {
		switch (search_->by) {
			case NodeSearch::By::NAME:
				return fits_pattern(utf8_of(node.get_name()), search_->what);
			case NodeSearch::By::GROUP:
				return node.is_in_group(wanted_);
			case NodeSearch::By::CLASS:
				break;
		}
		return node.is_class(wanted_) || script_info(node).is_wanted;
	}

	std::size_t kind_of(const godot::Node &node) {
		return lines_.kind("(" + utf8_of(node.get_class()) + ")" + script_info(node).path);
	}

	/// What the walk needs of a script, read once for all of its nodes.
	struct ScriptInfo {
		/// Its file after a space, or empty.
		std::string path;
		/// Whether it, or one that it extends, has the class name that is searched.
		bool is_wanted = false;
	};
	const ScriptInfo &script_info(const godot::Node &node) {
		const godot::Ref<godot::Script> script = script_of(node);
		const auto [found, is_new] = scripts_.try_emplace(script.is_null() ? 0 : script->get_instance_id());
		if (is_new && script.is_valid()) {
			const std::string path = utf8_of(script->get_path());
			found->second.path = path.empty() ? " with a script made by code" : " " + path;
			for (godot::Ref<godot::Script> one = script; one.is_valid() && !found->second.is_wanted; one = one->get_base_script()) {
				found->second.is_wanted = search_.has_value() && one->get_global_name() == wanted_;
			}
		}
		return found->second;
	}

	const std::string path_;
	const std::int32_t depth_;
	const std::optional<NodeSearch> search_;
	/// Its name as the engine has it. Any thread may let go of one.
	godot::StringName wanted_;
	bool has_begun_ = false;
	bool is_cut_ = false;
	TreeWalk walk_;
	NodeLines lines_;
	std::unordered_map<std::uint64_t, ScriptInfo> scripts_;
	std::int64_t looked_at_ = 0;
	std::int64_t first_frame_ = 0;
	std::int64_t frames_ = 0;
	Answer refusal_;
};

/// Whether `name` of `holder` is what the person typed into a field that hides it.
bool is_hidden_entry(const godot::Variant &holder, const std::string &name) {
	const auto *field = godot::Object::cast_to<godot::LineEdit>(holder.get_type() == godot::Variant::OBJECT ? holder.get_validated_object() : nullptr);
	return field != nullptr && field->is_secret() && name == "text";
}

/// Reads one node: what it is, its properties, its groups, and what its signals call.
class NodeWork : public Work {
public:
	NodeWork(std::string path, std::vector<std::string> properties) : path_(std::move(path)), asked_(std::move(properties)) {}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			const godot::Node *node = node_at(path_, refusal_);
			if (node == nullptr) {
				return Progress::DONE;
			}
			id_ = godot::ObjectID(node->get_instance_id());
			begin(*node);
			return Progress::GOES_ON;
		}
		// A getter of the game may free it.
		const auto *node = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(id_));
		if (node == nullptr) {
			refusal_ = Answer::refusal(code::NOT_FOUND, "The game freed the node during the call. Look for it again with `view` tree.");
			return Progress::DONE;
		}
		if (next_property_ < properties_.size()) {
			read(*node, properties_[next_property_++]);
		} else if (next_signal_ < signals_.size()) {
			read_signal(*node, signals_[next_signal_++]);
		}
		return next_property_ < properties_.size() || next_signal_ < signals_.size() ? Progress::GOES_ON : Progress::DONE;
	}
	Answer answer() override {
		if (!refusal_.code.empty()) {
			return std::move(refusal_);
		}
		Answer answer;
		answer.long_text = header_;
		add_part(answer.long_text, asked_.empty() ? "Variables of the script" : "Properties", variables_);
		add_part(answer.long_text, "Properties that differ from the default of the class", changed_);
		add_part(answer.long_text, "Signals", connections_);
		return answer;
	}

private:
	struct Property {
		std::string name;
		bool is_variable = false;
	};

	static void add_part(logic::TextEntries &text, const char *title, const logic::TextEntries &lines) {
		if (!lines.ends.empty()) {
			text.add("\n" + std::string(title) + ":");
			text.add(lines);
		}
	}

	void begin(const godot::Node &node) {
		class_ = node.get_class();
		std::string first = path_text(node) + " (" + utf8_of(class_) + ")";
		if (const std::int32_t children = node.get_child_count(true); children > 0) {
			first += ", " + std::to_string(children) + (children == 1 ? " child" : " children");
		}
		header_.add(first);
		if (const godot::Ref<godot::Script> script = script_of(node); script.is_valid()) {
			const std::string name = utf8_of(godot::String(script->get_global_name()));
			header_.add("\nScript: " + utf8_of(script->get_path()) + (name.empty() ? "" : " (" + name + ")"));
		}
		const godot::String scene = node.get_scene_file_path();
		if (!scene.is_empty()) {
			header_.add("\nScene: " + utf8_of(scene));
		}
		if (const godot::Node *owner = node.get_owner(); owner != nullptr && !owner->get_scene_file_path().is_empty()) {
			header_.add("\nPlaced in: " + utf8_of(owner->get_scene_file_path()));
		} else if (scene.is_empty()) {
			header_.add("\nMade by code: no scene file has it.");
		}
		if (!asked_.empty()) {
			for (std::string &name : asked_) {
				properties_.push_back({ name, true });
			}
			return;
		}
		std::string groups;
		const godot::TypedArray<godot::StringName> names = node.get_groups();
		for (std::int64_t index = 0; index < names.size(); ++index) {
			const std::string group = utf8_of(godot::String(names[index]));
			// The engine's own groups start with "_".
			if (!group.starts_with('_')) {
				groups += (groups.empty() ? "" : ", ") + group;
			}
		}
		if (!groups.empty()) {
			header_.add("\nGroups: " + groups);
		}
		const godot::TypedArray<godot::Dictionary> signals = node.get_signal_list();
		for (std::int64_t index = 0; index < signals.size(); ++index) {
			signals_.push_back(utf8_of(godot::Dictionary(signals[index])["name"]));
		}
		// The last use of the node: the game's own list of properties may free it.
		const godot::TypedArray<godot::Dictionary> properties = node.get_property_list();
		for (std::int64_t index = 0; index < properties.size(); ++index) {
			const godot::Dictionary property = properties[index];
			const std::uint64_t usage = property["usage"];
			const bool is_variable = (usage & godot::PROPERTY_USAGE_SCRIPT_VARIABLE) != 0;
			std::string name = utf8_of(property["name"]);
			// The header names the script.
			if ((is_variable || (usage & godot::PROPERTY_USAGE_DEFAULT) != 0) && name != "script") {
				properties_.push_back({ std::move(name), is_variable });
			}
		}
	}

	void read(const godot::Node &node, const Property &property) {
		logic::TextEntries &lines = property.is_variable ? variables_ : changed_;
		if (logic::is_secret_name(property.name)) {
			lines.add("\n  " + property.name + " = <secret>");
			return;
		}
		// The node is not used after this: a getter of the game may free it.
		godot::Variant value(&node);
		bool is_there = true;
		// `position:x` is the x of the position.
		for (std::size_t at = 0; is_there && at <= property.name.size();) {
			const std::size_t end = std::min(property.name.find(':', at), property.name.size());
			const std::string part = property.name.substr(at, end - at);
			if (is_hidden_entry(value, part)) {
				lines.add("\n  " + property.name + " = <secret>");
				return;
			}
			value = value.get_named(string_of(part), is_there);
			at = end + 1;
		}
		if (!is_there) {
			lines.add("\n  " + property.name + ": the node has no such property");
		} else if (property.is_variable ||
				value != godot::ClassDBSingleton::get_singleton()->class_get_property_default_value(class_, string_of(property.name))) {
			lines.add("\n  " + property.name + " = " + value_text(value));
		}
	}

	void read_signal(const godot::Node &node, const std::string &signal) {
		const godot::TypedArray<godot::Dictionary> connections = node.get_signal_connection_list(string_of(signal));
		std::int64_t count = 0;
		for (std::int64_t index = 0; index < connections.size(); ++index) {
			const godot::Callable callable = godot::Dictionary(connections[index])["callable"];
			// The engine connects itself to functions of its own, `Viewport::canvas_parent_mark_dirty`, which tell nobody anything.
			if (!godot::String(callable.get_method()).contains("::") && ++count <= MOST_NAMED) {
				connections_.add("\n  " + signal + " -> " + value_text(callable));
			}
		}
		if (count > MOST_NAMED) {
			connections_.add("\n  " + signal + " has " + std::to_string(count) + " connections");
		}
	}

	const std::string path_;
	std::vector<std::string> asked_;
	bool has_begun_ = false;
	godot::ObjectID id_;
	godot::String class_;
	std::vector<Property> properties_;
	std::vector<std::string> signals_;
	std::size_t next_property_ = 0;
	std::size_t next_signal_ = 0;
	logic::TextEntries header_;
	logic::TextEntries variables_;
	logic::TextEntries changed_;
	logic::TextEntries connections_;
	Answer refusal_;
};

} // namespace

void add_inspect_calls(std::vector<Call> &calls) {
	calls.push_back({ "tree", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
						 const std::string_view find = arguments.text("find").value_or("");
						 std::optional<NodeSearch> search = read_search(find);
						 if (!find.empty() && !search.has_value()) {
							 refusal = Answer::refusal(code::BAD_VALUE, "`find` needs a name after class: or group:.");
							 return nullptr;
						 }
						 const std::int64_t depth = std::clamp(arguments.number("depth").value_or(MOST_DEPTH), std::int64_t{ 0 }, MOST_DEPTH);
						 return std::make_unique<TreeWork>(std::string(arguments.text("path").value_or("/root")), depth, std::move(search));
					 } });
	calls.push_back({ "node", nullptr, [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
						 std::vector<std::string> properties;
						 for (const std::string_view name : arguments.texts("properties")) {
							 properties.emplace_back(name);
						 }
						 return std::make_unique<NodeWork>(std::string(arguments.text("path").value_or("/root")), std::move(properties));
					 } });
}

} // namespace gubbins::remote
