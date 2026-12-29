#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>
#include <utility>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/default_palette.h"
#include "core/gubbins_budget.h"
#include "core/gubbins_palette.h"

namespace gubbins {

/// The seam between the suite and the game it runs in: how the game colours, styles, translates and shows tooltips, its
/// budgets, its graphics tier, its memory pressure and its frame cap. A game keeps its own rules by overriding the
/// virtual methods in a script that extends `GubbinsHost` and installing it with `GubbinsHost.install`; every method it
/// does not override keeps the default described on the public method.
///
/// The suite asks only through the public methods, at the rate of what it shows, never every frame, and reads again
/// what it keeps of them when the host emits `changed` (a game calls `notify_changed` when its theme, budgets, tier or
/// language change).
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
	GDVIRTUAL0RC(godot::String, _frame_cap_name)
	GDVIRTUAL0RC(godot::Ref<godot::Theme>, _suite_theme)

public:
	/// The path of the shipped budgets the default host reads.
	static constexpr const char *DEFAULT_BUDGETS_PATH = "res://addons/gubbins/budgets/default.tres";

	/// The colour of `role` (such as `good`, `warning`, `bad`, `text`). Default: the host's `palette`, then the suite's
	/// default palette.
	godot::Color colour(const godot::StringName &role) const;

	/// Native: the colour of each role of the suite's default palette (`colour` of each), by `PaletteRole`, as a view
	/// reads them once a build or a host change.
	std::array<godot::Color, ROLE_MAX> role_colours() const;

	/// The theme the suite's own controls (its views, boards and dialogs) wear, or null to leave them to the game's own
	/// theme (the themes of the nodes above them, then the project's). Default: the host's `ui_theme` when it has one;
	/// else null when `use_project_theme` is on; else the shipped theme (`get_default_ui_theme`). A theme the game set
	/// on one of the suite's controls itself is never replaced, and no control of the game's own is ever restyled.
	godot::Ref<godot::Theme> suite_theme() const;

	/// The shipped theme (`GubbinsUiTheme.DEFAULT_PATH`) painted from this host's colours, made at the first ask and
	/// kept until the host changes (`notify_changed`); null when the theme is not installed.
	godot::Ref<godot::Theme> get_default_ui_theme() const;

	/// Shows `text` as a tooltip beside `rect` (in the viewport's coordinates) and returns true, or returns false to let
	/// the suite use Godot's own tooltip. Default: false.
	bool show_tooltip(const godot::String &text, const godot::Rect2 &rect) const;

	/// Hides a tooltip `show_tooltip` showed. Default: nothing.
	void hide_tooltip() const;

	/// The text of `key` in the player's language. Default: the engine's translation (`TranslationServer`).
	godot::String translate(const godot::StringName &key) const;

	/// A named value `translate_filled` puts in a text: its name, as the text writes it between braces, and its value.
	using Placeholder = std::pair<const char *, godot::Variant>;

	/// Native: the text of `key` in the player's language (`translate`), then each `{name}` in it filled with that
	/// placeholder's value (`String.format`). A sentence that carries a value is one key with a named placeholder
	/// ("{count} logical cores"), so a translator may move the value within it; the values are filled after
	/// translation, so they are never translated themselves.
	godot::String translate_filled(const godot::StringName &key, std::initializer_list<Placeholder> values) const;

	/// The budget of `figure` (such as `frame_ms`) at the graphics tier `tier`, or NAN for none. Default: the host's
	/// `budgets`, which the default host reads from `DEFAULT_BUDGETS_PATH` at its first ask; while a
	/// headset's session runs, the budget of `frame_ms` is the headset's refresh interval, and those of `fps` and of the
	/// frame's parts follow it (`logic::headset_budget`).
	/// The free memory of the machine (`machine_physical_free_bytes`, `machine_commit_free_bytes`) has a budget in every
	/// project: `logic::DEFAULT_FREE_FLOOR` where the host names none, and 0 for a host that wants none.
	double budget(const godot::StringName &figure, const godot::StringName &tier) const;

	/// The graphics tier in force, the key of `budget`. Default: `default`.
	godot::StringName tier_name() const;

	/// How far the game is short of memory: `system_shortfall` and `video_shortfall`, in bytes (0 for none). It may also
	/// give the figures "Bound by" shows of a shortfall: `available_bytes` (the memory left to allocate; the machine's own
	/// reading when absent), `video_used_bytes` and `video_bytes` (the card's memory in use and its size). Default: the
	/// free memory of the machine against its two budgets, and no `video_shortfall`, so that "Bound by" asks the system
	/// for it.
	godot::Dictionary memory_pressure() const;

	/// The shortest frame the game is held to, in milliseconds, or 0 when uncapped. Default: the longer of the frame
	/// cap (`Engine.max_fps`) and the refresh interval of the headset while its session runs, else, with vertical sync on, of
	/// the main screen.
	double frame_cap_ms() const;

	/// What holds the frame to `frame_cap_ms`, in the player's language, as "Bound by" names it ("Held by VSync at 144
	/// FPS"). Default: "VSync" where the vertical sync's interval is the longer, else "the frame cap", each through
	/// `translate`.
	godot::String frame_cap_name() const;

	/// The band of `value` for `figure` at the tier in force (`tier_name`), against `budget`, with the warning share of
	/// the host's `budgets`; BAND_NONE when the figure has no budget.
	GubbinsBudget::Band band_of(const godot::StringName &figure, double value, bool higher_is_worse) const;

	/// The theme's colours the default `_colour` reads, or null for the suite's default palette.
	void set_palette(const godot::Ref<GubbinsPalette> &palette);
	godot::Ref<GubbinsPalette> get_palette() const { return palette_; }

	/// The theme the default `_suite_theme` gives, or null for the shipped one (or the game's, with `use_project_theme`).
	void set_ui_theme(const godot::Ref<godot::Theme> &theme);
	godot::Ref<godot::Theme> get_ui_theme() const { return ui_theme_; }

	/// Whether the default `_suite_theme`, given no `ui_theme`, leaves the suite's controls to the game's own theme rather
	/// than the shipped one. Default: off.
	void set_use_project_theme(bool use);
	bool get_use_project_theme() const { return use_project_theme_; }

	/// How the suite's views move: MOTION_SYSTEM follows the system's reduce-animation setting (full motion where the
	/// system does not say), MOTION_FULL always eases, MOTION_REDUCED drops movement and keeps only short fades.
	enum Motion : std::int32_t {
		MOTION_SYSTEM,
		MOTION_FULL,
		MOTION_REDUCED,
	};
	void set_motion(Motion motion);
	Motion get_motion() const { return motion_; }
	/// Whether the suite's views drop movement now: `motion`, with MOTION_SYSTEM read from the system's setting.
	bool is_motion_reduced() const;

	/// The budgets the default `_budget` reads, and whose warning share bands every figure.
	void set_budgets(const godot::Ref<GubbinsBudget> &budgets);
	godot::Ref<GubbinsBudget> get_budgets() const;
	/// The share of a budget from which a figure is in the warning band: the `budgets`' own, or the default without any.
	double warning_share() const;

	/// Says that the host's colours, theme, budgets, tier or language changed: emits `changed`, so what the suite shows
	/// of them is read again once.
	void notify_changed();

	/// Makes `host` the one the suite asks, or the default when `host` is null.
	static void install(const godot::Ref<GubbinsHost> &host);

	/// The host the suite asks: the one installed, or a default host.
	static godot::Ref<GubbinsHost> get_installed();

	/// Lets the installed and the default host go; the library calls it as it unloads.
	static void free_installed();

private:
	/// The budget that the host or its resource names, or NAN for none.
	double own_budget(const godot::StringName &figure, const godot::StringName &tier) const;

	static godot::Ref<GubbinsHost> installed_;

	godot::Ref<GubbinsPalette> palette_;
	// Mutable: the default budgets load at the first ask, from a const reader.
	mutable godot::Ref<GubbinsBudget> budgets_;
	mutable bool budgets_loaded_ = false;
	godot::Ref<godot::Theme> ui_theme_;
	bool use_project_theme_ = false;
	Motion motion_ = MOTION_SYSTEM;
	// Mutable: painted at the first ask, from a const reader, and dropped when the host changes.
	mutable godot::Ref<godot::Theme> default_ui_theme_;
	mutable bool default_ui_theme_painted_ = false;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsHost::Motion);
