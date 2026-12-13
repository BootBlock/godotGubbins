#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace gubbins {

/// The seam between the suite and the game it runs in: how the game colours, translates and shows tooltips, its
/// budgets, its graphics tier, its memory pressure and its frame cap. A game keeps its own rules by overriding the
/// virtual methods in a script that extends `GubbinsHost` and installing it with `GubbinsHost.install`; every method it
/// does not override keeps the default described on the public method.
///
/// The suite asks only through the public methods, at the rate of what it shows, never every frame.
class GubbinsHost : public godot::RefCounted {
	GDCLASS(GubbinsHost, godot::RefCounted)

protected:
	static void _bind_methods();

	GDVIRTUAL1RC(godot::Color, _colour, godot::StringName)
	GDVIRTUAL2RC(bool, _show_tooltip, godot::String, godot::Rect2)
	GDVIRTUAL0C(_hide_tooltip)
	GDVIRTUAL1RC(godot::String, _translate, godot::StringName)
	GDVIRTUAL2RC(double, _budget, godot::StringName, godot::StringName)
	GDVIRTUAL0RC(godot::StringName, _tier_name)
	GDVIRTUAL0RC(godot::Dictionary, _memory_pressure)
	GDVIRTUAL0RC(double, _frame_cap_ms)

public:
	/// The colour of `role` (such as `good`, `warning`, `bad`, `text`). Default: the suite's palette.
	godot::Color colour(const godot::StringName &role) const;

	/// Shows `text` as a tooltip beside `rect` (in the viewport's coordinates) and returns true, or returns false to let
	/// the suite use Godot's own tooltip. Default: false.
	bool show_tooltip(const godot::String &text, const godot::Rect2 &rect) const;

	/// Hides a tooltip `show_tooltip` showed. Default: nothing.
	void hide_tooltip() const;

	/// The text of `key` in the player's language. Default: the engine's translation (`TranslationServer`).
	godot::String translate(const godot::StringName &key) const;

	/// The budget of `figure` (such as `frame_ms`) at the graphics tier `tier`, or NAN for none. Default: NAN.
	double budget(const godot::StringName &figure, const godot::StringName &tier) const;

	/// The graphics tier in force, the key of `budget`. Default: `default`.
	godot::StringName tier_name() const;

	/// How far the game is short of memory: `system_shortfall` and `video_shortfall`, in bytes (0 for none). Default:
	/// both 0, as the suite knows no budget of the game's.
	godot::Dictionary memory_pressure() const;

	/// The shortest frame the game is held to, in milliseconds, or 0 when uncapped. Default: the longer of the frame
	/// cap (`Engine.max_fps`) and, with vertical sync on, the main screen's refresh interval.
	double frame_cap_ms() const;

	/// Makes `host` the one the suite asks, or the default when `host` is null.
	static void install(const godot::Ref<GubbinsHost> &host);

	/// The host the suite asks: the one installed, or a default host.
	static godot::Ref<GubbinsHost> get_installed();

	/// Lets the installed and the default host go; the library calls it as it unloads.
	static void free_installed();

private:
	static godot::Ref<GubbinsHost> installed_;
};

} // namespace gubbins
