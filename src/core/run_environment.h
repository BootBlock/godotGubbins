#pragma once

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

class GubbinsHost;

/// Where the game runs, as an evidence bundle and a capture state it: the engine's version, the renderer, the platform,
/// and the hardware as classes (the processor's vendor and logical cores, the graphics adapter's vendor and whether it
/// is integrated, the memory's tier); never a model (but a headset's, which decides
/// its refresh rate and resolution), a serial, a machine's name or a user's.
struct RunEnvironment {
	godot::String engine;
	godot::String renderer;
	godot::String platform;
	/// The processor's class: its vendor and logical cores ("AMD, 16 logical cores").
	godot::String cpu;
	/// The graphics adapter's class: its vendor, and whether it is integrated where that is known ("NVIDIA, discrete").
	godot::String gpu;
	/// The physical memory's tier ("32 GiB class").
	godot::String memory;
	/// The headset's runtime, model and refresh rate; empty where no headset is measured.
	godot::String headset;

	/// The environment of the running game, its words translated by `host`.
	static RunEnvironment gather(const GubbinsHost &host);

	/// Each field by its name (`engine`, `renderer`, `platform`, `cpu`, `gpu`, `memory`, and `headset` where one is
	/// measured), as a bundle's JSON writes it.
	godot::Dictionary to_dictionary() const;
};

} // namespace gubbins
