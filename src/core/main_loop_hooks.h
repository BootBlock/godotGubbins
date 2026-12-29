#pragma once

namespace gubbins {

/// Told as each turn of the engine's main loop ends: after its physics, its process step and its draw, and before the
/// engine waits for the next frame.
class TurnListener {
public:
	virtual ~TurnListener() = default;
	virtual void turn_ended() = 0;

protected:
	TurnListener() = default;
	TurnListener(const TurnListener &) = default;
	TurnListener &operator=(const TurnListener &) = default;
};

/// The library's one registration of the engine's main loop callbacks. The engine keeps the last set that a library
/// registers, so no other code registers them. The main thread only. While nobody listens to the turns, the engine calls
/// nothing.
class MainLoopHooks {
public:
	/// Calls `on_startup` once, when the engine is ready and the first scene is made. Only while the library loads.
	static void set_startup(void (*on_startup)());

	/// Tells `listener` of each turn's end until it is removed. Add and remove each listener once.
	static void add_turn_listener(TurnListener *listener);
	static void remove_turn_listener(TurnListener *listener);

private:
	static void on_turn_end();
	static void register_callbacks();
};

} // namespace gubbins
