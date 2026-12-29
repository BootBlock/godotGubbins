#include "core/main_loop_hooks.h"

#include <gdextension_interface.h>

#include <godot_cpp/godot.hpp>

#include "core/logic/listener_list.h"

namespace gubbins {

namespace {

GDExtensionMainLoopCallbacks callbacks{};
int listener_count = 0;

logic::ListenerList<TurnListener> &listeners() {
	static logic::ListenerList<TurnListener> list;
	return list;
}

} // namespace

void MainLoopHooks::set_startup(void (*on_startup)()) {
	callbacks.startup_func = on_startup;
	register_callbacks();
}

void MainLoopHooks::add_turn_listener(TurnListener *listener) {
	listeners().add(listener);
	if (listener_count++ == 0) {
		callbacks.frame_func = &MainLoopHooks::on_turn_end;
		register_callbacks();
	}
}

void MainLoopHooks::remove_turn_listener(TurnListener *listener) {
	listeners().remove(listener);
	if (--listener_count == 0) {
		callbacks.frame_func = nullptr;
		register_callbacks();
	}
}

void MainLoopHooks::on_turn_end() {
	listeners().tell([](TurnListener &listener) { listener.turn_ended(); });
}

void MainLoopHooks::register_callbacks() {
	// godot-cpp registers these only for a library that begins at the core level.
	godot::gdextension_interface::register_main_loop_callbacks(godot::gdextension_interface::library, &callbacks);
}

} // namespace gubbins
