#include "modules/remote/headless_view.h"

#include <cstdint>
#include <string>
#include <vector>

#include <gdextension_interface.h>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/text.h"
#include "modules/remote/platform/system.h"

namespace gubbins::remote {

namespace {

/// The size that the engine gives a game without a window.
constexpr std::int32_t ENGINE_SIDE = 64;

bool is_headless() {
	return godot::DisplayServer::get_singleton()->get_name() == "headless";
}

/// The size that the engine gives the window of a game that has one.
godot::Vector2i window_size() {
	const auto read = [](const char *name) {
		const godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
		return settings->has_setting(name) ? static_cast<std::int32_t>(settings->get_setting_with_override(name)) : 0;
	};
	const auto side = [&read](const char *override_name, const char *name) {
		const std::int32_t other = read(override_name);
		return other > 0 ? other : read(name);
	};
	godot::Vector2i size(side("display/window/size/window_width_override", "display/window/size/viewport_width"),
			side("display/window/size/window_height_override", "display/window/size/viewport_height"));
	// The engine takes this argument out of the command line that it gives a script.
	const std::vector<std::string> arguments = command_line();
	for (std::size_t index = 0; index + 1 < arguments.size() && arguments[index] != "--"; ++index) {
		if (arguments[index] == "--resolution") {
			const godot::PackedStringArray sides = string_of(arguments[index + 1]).split("x");
			if (sides.size() == 2) {
				size = godot::Vector2i(static_cast<std::int32_t>(sides[0].to_int()), static_cast<std::int32_t>(sides[1].to_int()));
			}
		}
	}
	return size;
}

} // namespace

godot::Vector2i HeadlessView::wanted_;

void HeadlessView::take_project_size() {
	// The library loads before the engine shows its display server to extensions, and godot-cpp registers this only for a
	// library that begins at the core level.
	static const GDExtensionMainLoopCallbacks callbacks{ &HeadlessView::on_startup, nullptr, nullptr };
	godot::gdextension_interface::register_main_loop_callbacks(godot::gdextension_interface::library, &callbacks);
}

void HeadlessView::on_startup() {
	if (!is_headless()) {
		return;
	}
	wanted_ = window_size();
	// An autoload may have set a size already.
	if (wanted_.x > 0 && wanted_.y > 0 && size() == godot::Vector2i(ENGINE_SIDE, ENGINE_SIDE)) {
		godot::DisplayServer::get_singleton()->window_set_size(wanted_);
	}
}

std::optional<godot::Vector2i> HeadlessView::size() {
	return is_headless() ? std::optional(godot::DisplayServer::get_singleton()->window_get_size()) : std::nullopt;
}

bool HeadlessView::has_project_size() {
	return size() == wanted_;
}

} // namespace gubbins::remote
