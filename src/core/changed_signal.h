#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/callable.hpp>

namespace gubbins {

/// Connects `relay` to `resource`'s `changed` signal when `listen`, and disconnects it when not. A call that would change
/// nothing does nothing, so an owner states what it wants each time its activity changes.
template <typename T>
void listen_to_changed(const godot::Ref<T> &resource, const godot::Callable &relay, bool listen) {
	if (resource.is_null()) {
		return;
	}
	const bool connected = resource->is_connected("changed", relay);
	if (listen && !connected) {
		resource->connect("changed", relay);
	} else if (!listen && connected) {
		resource->disconnect("changed", relay);
	}
}

/// Holds `next` in `held`, moving `relay`'s connection to `changed` with it (connected only when `listen`). Answers
/// whether `held` changed.
template <typename T>
bool rebind_changed(godot::Ref<T> &held, const godot::Ref<T> &next, const godot::Callable &relay, bool listen) {
	if (held == next) {
		listen_to_changed(held, relay, listen);
		return false;
	}
	listen_to_changed(held, relay, false);
	held = next;
	listen_to_changed(held, relay, listen);
	return true;
}

} // namespace gubbins
