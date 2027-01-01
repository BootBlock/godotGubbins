#include "modules/remote/open_windows.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include <godot_cpp/classes/accept_dialog.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/node_access.h"
#include "modules/remote/value_text.h"

namespace gubbins::remote {

namespace {

/// The most windows that an answer names.
constexpr std::size_t MOST_NAMED = 5;

std::string window_line(const godot::Window &window) {
	const auto *dialog = godot::Object::cast_to<godot::AcceptDialog>(&window);
	std::string line = "\n  Open window of the game: " + utf8_of(window.get_class()) + " " + value_text(window.get_title());
	if (dialog != nullptr) {
		line += " with the text " + value_text(dialog->get_text());
	}
	return line + (window.is_exclusive() ? ", takes all input" : "") + ", " + path_text(window) + ".";
}

} // namespace

std::vector<godot::Window *> system_windows() {
	std::vector<godot::Window *> windows;
	const godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	const godot::PackedInt32Array shown = display->get_window_list();
	for (std::int64_t index = 0; index < shown.size(); ++index) {
		const godot::ObjectID id(display->window_get_attached_instance_id(shown[index]));
		if (auto *window = godot::Object::cast_to<godot::Window>(godot::ObjectDB::get_instance(id))) {
			windows.push_back(window);
		}
	}
	return windows;
}

void add_open_windows(logic::TextEntries &lines) {
	const godot::SceneTree *tree = running_tree();
	const godot::Window *root = tree == nullptr ? nullptr : tree->get_root();
	if (root == nullptr) {
		return;
	}
	std::vector<const godot::Window *> windows{ root };
	// Then those that the game draws inside another one.
	for (const godot::Window *window : system_windows()) {
		windows.push_back(window);
	}
	std::unordered_set<const godot::Window *> seen;
	std::size_t count = 0;
	for (std::size_t next = 0; next < windows.size(); ++next) {
		const godot::Window *window = windows[next];
		if (!seen.insert(window).second) {
			continue;
		}
		const godot::TypedArray<godot::Window> inside = window->get_embedded_subwindows();
		for (std::int64_t index = 0; index < inside.size(); ++index) {
			if (const auto *one = godot::Object::cast_to<godot::Window>(inside[index])) {
				windows.push_back(one);
			}
		}
		// The engine clears the first flag of its tooltips, and lets the mouse through them.
		const bool is_passing = window->get_flag(godot::Window::FLAG_POPUP) || window->get_flag(godot::Window::FLAG_MOUSE_PASSTHROUGH);
		if (window != root && window->is_visible() && !is_passing && ++count <= MOST_NAMED) {
			lines.add(window_line(*window));
		}
	}
	if (count > MOST_NAMED) {
		lines.add("\n  " + std::to_string(count - MOST_NAMED) + " more windows of the game are open.");
	}
}

} // namespace gubbins::remote
