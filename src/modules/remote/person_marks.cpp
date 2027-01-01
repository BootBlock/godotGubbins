#include "modules/remote/person_marks.h"

#include <algorithm>
#include <array>
#include <cstddef>

#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/sub_viewport_container.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/gubbins_host.h"
#include "core/project_setting.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/headset.h"
#include "modules/remote/logic/input_plan.h"
#include "modules/remote/logic/pad.h"
#include "modules/remote/node_access.h"
#include "modules/remote/open_windows.h"
#include "modules/remote/value_text.h"

namespace gubbins::remote {

namespace {

const char *const MARK_KEY_SETTING = "gubbins/remote/mark_key";
const char *const KEYS_IN_USE_SETTING = "gubbins/remote/keys_in_use";
const char *const SIGNAL_INPUT = "window_input";
/// What a button of a gamepad begins with. The keyboard has an A too.
constexpr std::string_view PAD_PREFIX = "pad ";
/// Without F6, F7 and F8, with which the editor starts, pauses and stops the game, F12, with which Steam takes a picture, F10,
/// which consoles of games often read, and Insert, which the engine's own text fields have as an action.
constexpr std::array<std::string_view, 4> USUAL_KEYS{ "F9", "F11", "Pause", "ScrollLock" };
constexpr std::int64_t HELD_MASK = static_cast<std::int64_t>(godot::KEY_MASK_CTRL) | godot::KEY_MASK_SHIFT | godot::KEY_MASK_ALT | godot::KEY_MASK_META;
/// The most views inside the window whose cameras an event names.
constexpr std::size_t MOST_VIEWS = 4;
constexpr std::int64_t CONFIRMS_USEC = 2'000'000;

/// A key that others can be held with: the engine's bit for it as a held one, and its code.
struct HeldKey {
	std::int64_t mask;
	std::int64_t code;
};
constexpr std::array<HeldKey, 4> HELD_KEYS{ { { godot::KEY_MASK_CTRL, godot::KEY_CTRL }, { godot::KEY_MASK_SHIFT, godot::KEY_SHIFT }, { godot::KEY_MASK_ALT, godot::KEY_ALT }, { godot::KEY_MASK_META, godot::KEY_META } } };

/// The key that `text` names, or nothing: "F9", "Ctrl+Shift+F9", "Shift", "pad Back".
std::optional<MarkKey> read_key(std::string_view text) {
	if (text.starts_with(PAD_PREFIX)) {
		const std::optional<PadPart> part = pad_part(text.substr(PAD_PREFIX.size()));
		return part.has_value() && part->kind == PadPart::Kind::BUTTON ? std::optional(MarkKey{ std::string(PAD_PREFIX) + std::string(part->name), true, part->number, 0, {} }) : std::nullopt;
	}
	const std::optional<KeyChord> chord = read_chord(text);
	const godot::OS *os = godot::OS::get_singleton();
	const godot::Key key = chord.has_value() ? os->find_keycode_from_string(string_of(chord->key)) : godot::KEY_NONE;
	if (key == godot::KEY_NONE) {
		return std::nullopt;
	}
	MarkKey read{ {}, false, key, 0, {} };
	const std::array<bool, HELD_KEYS.size()> are_held{ chord->ctrl, chord->shift, chord->alt, chord->meta };
	for (std::size_t index = 0; index < HELD_KEYS.size(); ++index) {
		if (are_held[index]) {
			read.held |= HELD_KEYS[index].mask;
			read.held_codes[index] = HELD_KEYS[index].code;
		}
	}
	read.name = utf8_of(os->get_keycode_string(static_cast<godot::Key>(key | read.held)));
	return read;
}

/// The key that `text` names, if it can mark a moment. Ctrl, Shift, Alt and Meta cannot: a press of Ctrl alone has Ctrl held too.
std::optional<MarkKey> read_marking_key(std::string_view text) {
	std::optional<MarkKey> key = read_key(text);
	const bool is_held_key = key.has_value() && !key->is_pad && std::ranges::find(HELD_KEYS, key->code, &HeldKey::code) != HELD_KEYS.end();
	return is_held_key ? std::nullopt : key;
}

/// What the actions of the game wait for.
std::vector<BoundInput> bound_inputs() {
	std::vector<BoundInput> bound;
	godot::InputMap *map = godot::InputMap::get_singleton();
	const godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	const godot::TypedArray<godot::StringName> actions = map->get_actions();
	for (std::int64_t action = 0; action < actions.size(); ++action) {
		const godot::StringName name = actions[action];
		const std::string owner = "the action " + utf8_of(godot::String(name));
		const godot::TypedArray<godot::InputEvent> events = map->action_get_events(name);
		for (std::int64_t index = 0; index < events.size(); ++index) {
			const auto *event = static_cast<godot::Object *>(events[index]);
			if (const auto *key = godot::Object::cast_to<godot::InputEventKey>(event)) {
				const godot::Key place = key->get_physical_keycode();
				bound.push_back({ owner, false, { key->get_keycode(), place, place == godot::KEY_NONE ? godot::KEY_NONE : display->keyboard_get_keycode_from_physical(place), key->get_key_label() },
						static_cast<std::int64_t>(key->get_modifiers_mask()) & HELD_MASK });
			} else if (const auto *button = godot::Object::cast_to<godot::InputEventJoypadButton>(event)) {
				BoundInput one{ owner, true, {}, 0 };
				one.codes.fill(button->get_button_index());
				bound.push_back(std::move(one));
			}
		}
	}
	return bound;
}

/// Adds the keys that the project says its code reads. Answers the fault, or empty.
std::string add_keys_in_use(std::vector<BoundInput> &bound) {
	for (const std::string &name : strings_of(read_setting<godot::PackedStringArray>(KEYS_IN_USE_SETTING, {}))) {
		const std::optional<MarkKey> key = read_key(name);
		if (!key.has_value()) {
			return std::string("The Project Setting `") + KEYS_IN_USE_SETTING + "` has " + name + ", which is no key. Correct it, such as F9, Ctrl+M or pad Back.";
		}
		bound.push_back({ std::string("the game, as `") + KEYS_IN_USE_SETTING + "` says", key->is_pad, { key->code, key->code, key->code, key->code }, key->held });
	}
	return {};
}

/// The camera of `view` and where it is, or empty for none.
std::string camera_of(const godot::Viewport &view) {
	if (const godot::Camera3D *camera = view.get_camera_3d()) {
		return "camera " + path_text(*camera) + " at " + value_text(camera->get_global_position()) + ", turned " + value_text(camera->get_global_rotation_degrees()) + " degrees";
	}
	if (const godot::Camera2D *camera = view.get_camera_2d()) {
		return "camera " + path_text(*camera) + " with its centre at " + value_text(camera->get_screen_center_position()) + ", zoom " + value_text(camera->get_zoom());
	}
	return {};
}

/// The cameras through which the person sees the game. A game that shows its 3D world in a part of the window, or splits the
/// window between players, has them in views of their own.
std::string cameras_text(const godot::Window &window) {
	std::string text = camera_of(window);
	if (window.get_camera_3d() != nullptr) {
		return text;
	}
	const godot::TypedArray<godot::Node> places = window.find_children("*", "SubViewportContainer", true, false);
	std::size_t named = 0;
	for (std::int64_t place = 0; place < places.size() && named < MOST_VIEWS; ++place) {
		const auto *container = godot::Object::cast_to<godot::SubViewportContainer>(places[place]);
		if (container == nullptr || !container->is_visible_in_tree()) {
			continue;
		}
		for (std::int32_t child = 0; child < container->get_child_count(); ++child) {
			const auto *view = godot::Object::cast_to<godot::SubViewport>(container->get_child(child));
			if (const std::string inside = view == nullptr ? std::string() : camera_of(*view); !inside.empty()) {
				text += (text.empty() ? "" : ", ") + inside;
				++named;
			}
		}
	}
	return text.empty() ? "no camera in the main window" : text;
}

/// What each card of a watch begins with.
godot::String card_title(const GubbinsHost &host) {
	return host.translate("An agent is watching this game.");
}

std::string scene_text() {
	const godot::SceneTree *tree = running_tree();
	const godot::Node *scene = tree == nullptr ? nullptr : tree->get_current_scene();
	if (scene == nullptr) {
		return "no scene";
	}
	const std::string path = utf8_of(scene->get_scene_file_path());
	return "scene " + (path.empty() ? path_text(*scene) : path);
}

} // namespace

PersonMarks *PersonMarks::listening_ = nullptr;

void PersonMarks::declare_settings() {
	declare_setting(MARK_KEY_SETTING, godot::String(), false);
	declare_setting(KEYS_IN_USE_SETTING, godot::PackedStringArray(), false);
}

std::optional<MarkKey> PersonMarks::hold(const std::string &wanted, std::string &problem) {
	if (runs_in_headset()) {
		problem = "`on` person is not available in a headset yet, because the player sees neither the card nor the key. Watch a figure or the log.";
		return std::nullopt;
	}
	if (HeadlessView::size().has_value() && !godot::OS::get_singleton()->has_environment(TEST_ENVIRONMENT)) {
		problem = "This game has no window, so nobody can press a key in it. Start it without `headless`.";
		return std::nullopt;
	}
	std::optional<MarkKey> given;
	if (!wanted.empty()) {
		given = read_marking_key(wanted);
		if (!given.has_value()) {
			problem = wanted + " is no key that can mark a moment. Use one as `input` names it, such as F9, Ctrl+Shift+F9 or pad Back.";
			return std::nullopt;
		}
	} else if (!held_.empty()) {
		given = held_.front()->key;
	}
	auto held = std::find_if(held_.begin(), held_.end(), [&given](const auto &one) { return one->key == given; });
	if (held == held_.end()) {
		std::vector<BoundInput> bound = bound_inputs();
		problem = add_keys_in_use(bound);
		// The setting of the project counts only where the agent gave no key.
		const std::string own = given.has_value() ? std::string() : utf8_of(read_setting<godot::String>(MARK_KEY_SETTING, {}));
		const std::optional<MarkKey> of_project = read_marking_key(own);
		if (problem.empty() && !own.empty() && !of_project.has_value()) {
			problem = std::string("The Project Setting `") + MARK_KEY_SETTING + "` is " + own + ", which is no key. Correct it, such as F9, Ctrl+M or pad Back.";
		}
		if (!problem.empty()) {
			return std::nullopt;
		}
		std::vector<MarkKey> usual;
		for (const std::string_view name : USUAL_KEYS) {
			usual.push_back(*read_key(name));
		}
		MarkChoice choice = choose_mark_key(given, of_project, usual, bound);
		if (!choice.key.has_value()) {
			problem = std::move(choice.problem);
			return std::nullopt;
		}
		held = held_.insert(held_.end(), std::make_unique<Held>());
		(*held)->key = std::move(*choice.key);
		(*held)->ask();
		listen();
	}
	++(*held)->holders;
	return (*held)->key;
}

void PersonMarks::release(const MarkKey &key) {
	std::erase_if(held_, [&key](const auto &one) { return one->key == key && --one->holders == 0; });
	if (held_.empty()) {
		stop_listening();
	}
}

void PersonMarks::confirm(const Press &press) {
	const auto held = std::find_if(held_.begin(), held_.end(), [&press](const auto &one) { return one->key == press.key; });
	if (held != held_.end()) {
		const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
		(*held)->card.show({ card_title(**host), { host->translate_filled("Noted at {time}.", { { "time", string_of(press.time) } }) }, {} });
		(*held)->confirms_until_usec = press.at_usec + CONFIRMS_USEC;
	}
}

void PersonMarks::update(std::int64_t now_usec) {
	if (is_held()) {
		listen();
	}
	for (const std::unique_ptr<Held> &held : held_) {
		if (held->confirms_until_usec != 0 && now_usec >= held->confirms_until_usec) {
			held->ask();
		} else {
			held->card.fit();
		}
	}
}

void PersonMarks::Held::ask() {
	confirms_until_usec = 0;
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	card.show({ card_title(**host),
			{ key.is_pad ? host->translate_filled("Press {button} on the gamepad when something feels wrong.", { { "button", string_of(std::string_view(key.name).substr(PAD_PREFIX.size())) } }) :
						   host->translate_filled("Press {key} when something feels wrong.", { { "key", string_of(key.name) } }) },
			{} });
}

void PersonMarks::on_shared_input(const godot::Ref<godot::InputEvent> &event) {
	if (listening_ != nullptr && event.is_valid()) {
		listening_->on_input(**event);
	}
}

void PersonMarks::on_input(const godot::InputEvent &event) {
	const auto *key = godot::Object::cast_to<godot::InputEventKey>(&event);
	const auto *button = godot::Object::cast_to<godot::InputEventJoypadButton>(&event);
	if ((key == nullptr && button == nullptr) || !event.is_pressed() || event.is_echo()) {
		return;
	}
	const std::int64_t code = key != nullptr ? static_cast<std::int64_t>(key->get_keycode()) : static_cast<std::int64_t>(button->get_button_index());
	const std::int64_t held_then = key != nullptr ? static_cast<std::int64_t>(key->get_modifiers_mask()) & HELD_MASK : 0;
	const auto held = std::find_if(held_.begin(), held_.end(), [&](const auto &one) { return one->key.is_pressed(button != nullptr, code, held_then); });
	const godot::SceneTree *tree = running_tree();
	if (held == held_.end() || tree == nullptr || tree->get_root() == nullptr) {
		return;
	}
	const godot::Time *clock = godot::Time::get_singleton();
	std::string time = utf8_of(clock->get_time_string_from_system());
	std::string text = "pressed " + (*held)->key.name + " at " + time + ", " + scene_text() + ", " + cameras_text(*tree->get_root());
	presses_.push_back({ (*held)->key, static_cast<std::int64_t>(clock->get_ticks_usec()), std::move(time), std::move(text) });
}

void PersonMarks::listen() {
	std::erase_if(windows_, [](const godot::ObjectID &id) { return godot::ObjectDB::get_instance(id) == nullptr; });
	// The engine gives a key to the window with the focus alone, and emits the signal before the game gets the event. So a game
	// that is paused or marks each event as handled hides none.
	std::vector<godot::Window *> shown = system_windows();
	// A game without a window has its main one too.
	if (const godot::SceneTree *tree = running_tree(); tree != nullptr && tree->get_root() != nullptr) {
		shown.push_back(tree->get_root());
	}
	for (godot::Window *window : shown) {
		const godot::ObjectID id(window->get_instance_id());
		if (std::ranges::find(windows_, id) == windows_.end()) {
			window->connect(SIGNAL_INPUT, callable_mp_static(&PersonMarks::on_shared_input));
			windows_.push_back(id);
		}
	}
	listening_ = this;
}

void PersonMarks::stop_listening() {
	listening_ = nullptr;
	for (const godot::ObjectID &id : windows_) {
		if (godot::Object *window = godot::ObjectDB::get_instance(id)) {
			window->disconnect(SIGNAL_INPUT, callable_mp_static(&PersonMarks::on_shared_input));
		}
	}
	windows_.clear();
	presses_.clear();
}

} // namespace gubbins::remote
