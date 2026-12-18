#pragma once

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// Hands `text` to the system clipboard (`DisplayServer.clipboard_set`) and answers whether there was one to take it:
/// a display with none (a headless run) takes nothing, and the caller says so rather than claiming a copy.
inline bool copy_to_clipboard(const godot::String &text) {
	godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	if (display == nullptr || !display->has_feature(godot::DisplayServer::FEATURE_CLIPBOARD)) {
		return false;
	}
	display->clipboard_set(text);
	return true;
}

} // namespace gubbins
