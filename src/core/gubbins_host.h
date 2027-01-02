#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/gubbins_budget.h"
#include "core/logic/pace.h"
#include "core/palettes.h"

namespace gubbins {

/// The seam between the suite and the game it runs in: how the game translates, its budgets, its graphics tier, its memory pressure and its frame cap. A game keeps its own rules by overriding the
/// virtual methods in a script that extends `GubbinsHost` and installing it with `GubbinsHost.install`; every method it
/// does not override keeps the default described on the public method.
///
/// The suite asks only through the public methods, at the rate of what it shows, never every frame, and reads again
/// what it keeps of them when the host emits `changed` (a game calls `notify_changed` when its budgets, tier or
/// language change). How the suite looks is its own: a game chooses only one of its three palettes.
class GubbinsHost : public godot::RefCounted {
	GDCLASS(GubbinsHost, godot::RefCounted)

protected:
	static void _bind_methods();

	GDVIRTUAL1RC(godot::String, _translate, godot::StringName)
	GDVIRTUAL2RC(double, _budget, godot::StringName, godot::StringName)
	GDVIRTUAL0RC(godot::StringName, _tier_name)
	GDVIRTUAL0RC(godot::Dictionary, _memory_pressure)
	GDVIRTUAL0RC(double, _frame_cap_ms)
	GDVIRTUAL0RC(godot::String, _frame_cap_name)
	GDVIRTUAL0RC(bool, _measures_play)

public:
	/// The path of the shipped budgets the default host reads.
	static constexpr const char *DEFAULT_BUDGETS_PATH = "res://addons/gubbins/budgets/default.tres";

	/// The colour of `role` (such as `good`, `warning`, `bad`, `text`) in the palette that `colour_scheme` chooses.
	godot::Color colour(const godot::StringName &role) const;

	/// The name of each role.
	static godot::PackedStringArray get_colour_roles();

	/// Native: the colour of each role (`colour` of each), by `PaletteRole`, as a view
	/// reads them once a build or a host change.
	std::array<godot::Color, ROLE_MAX> role_colours() const;

	/// The theme that every control of the suite wears: the one in `GubbinsUiTheme.PATH`, painted from this host's colours.
	/// It is made at the first ask and kept until the host changes (`notify_changed`); null when it is not installed. No
	/// theme, font or colour of the game reaches a control of the suite, and this one reaches no control of the game.
	godot::Ref<godot::Theme> suite_theme() const;

	/// Native: a host of its own that gives each text as the source has it, in English: for a text whose reader is the
	/// suite's own project, whatever language the game runs in.
	static godot::Ref<GubbinsHost> in_source_language();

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
	/// the main screen. A new rate of the screen is known after about 2 s, because the system takes long to tell it. See `keep_screen_known`.
	/// The mailbox mode of the vertical sync is no cap, because the game does not wait for the screen in it.
	double frame_cap_ms() const;

	/// The pace with `frame_cap_ms` and no times yet. Its wait is inside the draw where the vertical sync or a headset
	/// holds the frame, and not `Engine.max_fps`, which waits between two frames.
	logic::Pace pace() const;
	/// Whether `pace` takes the rate of the screen from `usec` (`Time.get_ticks_usec`) or later. If not, a call in a later frame
	/// knows it.
	static bool knows_screen_since(std::int64_t usec);
	/// Keeps the rate of the screen for a caller that needs `pace` or `frame_cap_ms` less often than each 1.5 s. It calls this in
	/// between, or it waits for the system each time.
	static void keep_screen_known();

	/// What holds the frame to `frame_cap_ms`, in the player's language, as "Bound by" names it ("Held by VSync at 144
	/// FPS"). Default: "VSync" where the vertical sync's interval is the longer, else "the frame cap", each through
	/// `translate`.
	godot::String frame_cap_name() const;

	/// Whether the budgets count now. Default: true. A game says no while what it shows is no play: a loading screen, a film of
	/// fixed steps or a benchmark of its own.
	bool measures_play() const;

	/// The band of `value` for `figure` at the tier in force (`tier_name`), against `budget`, with the warning share of
	/// the host's `budgets`; BAND_NONE when the figure has no budget.
	GubbinsBudget::Band band_of(const godot::StringName &figure, double value, bool higher_is_worse) const;

	/// The suite's palettes, by their place in `PALETTES`.
	enum ColourScheme : std::int32_t {
		SCHEME_DARK,
		SCHEME_LIGHT,
		SCHEME_HIGH_CONTRAST,
		SCHEME_MAX,
	};
	/// Which of the suite's palettes its views, boards and dialogs have. Default: SCHEME_DARK.
	void set_colour_scheme(ColourScheme scheme);
	ColourScheme get_colour_scheme() const { return colour_scheme_; }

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
	/// The palette that `colour_scheme` chooses.
	const PaletteTable &chosen_palette() const { return PALETTES[static_cast<std::size_t>(colour_scheme_)]; }

	/// The budget that the host or its resource names, or NAN for none.
	double own_budget(const godot::StringName &figure, const godot::StringName &tier) const;

	/// The options that are gone. Each only says so, and reads as it did while a game had not set it.
	void set_palette(const godot::Variant &value);
	void set_ui_theme(const godot::Variant &value);
	void set_use_project_theme(const godot::Variant &value);
	godot::Variant get_palette() const;
	godot::Variant get_ui_theme() const;
	bool get_use_project_theme() const;
	/// The methods that are gone. A game's script that calls one still compiles, and is told so.
	bool show_tooltip(const godot::String &text, const godot::Rect2 &rect) const;
	void hide_tooltip() const;
	godot::Ref<godot::Theme> get_default_ui_theme() const;

	static godot::Ref<GubbinsHost> installed_;

	/// Whether it translates, or gives each text as the source has it.
	bool is_translating_ = true;

	// Mutable: the default budgets load at the first ask, from a const reader.
	mutable godot::Ref<GubbinsBudget> budgets_;
	mutable bool budgets_loaded_ = false;
	ColourScheme colour_scheme_ = SCHEME_DARK;
	Motion motion_ = MOTION_SYSTEM;
	// Mutable: painted at the first ask, from a const reader, and dropped when the host changes.
	mutable godot::Ref<godot::Theme> theme_;
	mutable bool is_theme_painted_ = false;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsHost::ColourScheme);
VARIANT_ENUM_CAST(gubbins::GubbinsHost::Motion);
