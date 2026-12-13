## The host seam: the default host's answers, and a script host's overrides reached through the same calls.
extends RefCounted

const Checks := preload("res://tests/checks.gd")


class GameHost extends GubbinsHost:
	func _colour(role: StringName) -> Color:
		return Color.RED if role == &"bad" else Color.WHITE

	func _budget(figure: StringName, tier: StringName) -> float:
		return 16.6 if figure == &"frame_ms" and tier == &"high" else NAN

	func _tier_name() -> StringName:
		return &"high"


func run(checks: Checks, _tree: SceneTree) -> void:
	var default_host := GubbinsHost.new()
	checks.expect(default_host.colour(&"good") != default_host.colour(&"bad"), "good and bad differ")
	checks.expect(default_host.colour(&"good") != Color(1, 0, 1), "the default palette has a good colour")
	checks.expect(default_host.colour(&"no such role") == Color(1, 0, 1), "a role not in the palette reads magenta")
	var shipped: GubbinsBudget = load("res://addons/gubbins/budgets/default.tres")
	checks.expect(shipped != null, "the shipped budgets load")
	checks.expect_near(default_host.budget(&"frame_ms", &"default"), 16.67, 0.0001,
			"the default host reads the shipped budgets")
	checks.expect_near(default_host.budget(&"frame_ms", &"no such tier"), 16.67, 0.0001,
			"a tier with no budget of its own falls back to the default tier")
	checks.expect(is_nan(default_host.budget(&"no such figure", &"default")), "a figure with no budget has none")
	checks.expect_eq(default_host.band_of(&"frame_ms", 10.0, true), GubbinsBudget.BAND_GOOD, "well inside is good")
	checks.expect_eq(default_host.band_of(&"frame_ms", 15.0, true), GubbinsBudget.BAND_WARNING,
			"past the warning share is a warning")
	checks.expect_eq(default_host.band_of(&"frame_ms", 20.0, true), GubbinsBudget.BAND_BAD, "over budget is bad")
	checks.expect_eq(default_host.band_of(&"fps", 30.0, false), GubbinsBudget.BAND_BAD,
			"too few frames a second is bad")
	checks.expect_eq(default_host.band_of(&"no such figure", 1.0, true), GubbinsBudget.BAND_NONE,
			"a figure with no budget has no band")
	_check_palette(checks)
	checks.expect_eq(default_host.tier_name(), &"default", "the default tier")
	checks.expect_eq(default_host.translate(&"plain text"), "plain text", "an untranslated key reads as itself")
	checks.expect(not default_host.show_tooltip("text", Rect2()), "the default host leaves tooltips to Godot")
	var pressure := default_host.memory_pressure()
	checks.expect_eq(pressure.get("system_shortfall"), 0, "no system shortfall by default")
	checks.expect_eq(pressure.get("video_shortfall"), 0, "no video shortfall by default")
	var max_fps := Engine.max_fps
	Engine.max_fps = 50
	checks.expect(default_host.frame_cap_ms() >= 20.0, "a 50 fps cap holds a frame to 20 ms or more")
	Engine.max_fps = max_fps

	var game := GameHost.new()
	checks.expect_eq(game.colour(&"bad"), Color.RED, "a script host's colour is used")
	checks.expect_near(game.budget(&"frame_ms", game.tier_name()), 16.6, 0.0001, "a script host's budget is used")
	checks.expect_eq(game.translate(&"kept"), "kept", "a method it does not override keeps the default")

	GubbinsHost.install(game)
	checks.expect(GubbinsHost.get_installed() == game, "the installed host is the one asked")
	GubbinsHost.install(null)
	checks.expect(GubbinsHost.get_installed() != game, "installing none goes back to a default host")


## A host's palette: its roles override the default, the rest keep it, and an edit tells the host's listeners.
func _check_palette(checks: Checks) -> void:
	var host := GubbinsHost.new()
	var heard := [0]
	host.changed.connect(func() -> void: heard[0] += 1)
	var palette := GubbinsPalette.new()
	palette.colours = {&"good": Color.CYAN}
	host.palette = palette
	checks.expect_eq(heard[0], 1, "setting a palette tells the host's listeners")
	checks.expect_eq(host.colour(&"good"), Color.CYAN, "a palette's role overrides the default")
	checks.expect_eq(host.colour(&"bad"), GubbinsPalette.default_colour(&"bad"), "a role it leaves keeps the default")
	palette.colours = {&"good": Color.WHITE}
	checks.expect_eq(heard[0], 2, "an edit of the palette tells the host's listeners")
	checks.expect_eq(host.colour(&"good"), Color.WHITE, "the edit shows")
	host.palette = null
	palette.colours = {}
	checks.expect_eq(heard[0], 3, "a palette let go no longer tells the host (only its removal did)")
	for role in GubbinsPalette.get_default_roles():
		checks.expect(host.colour(role) != Color(1, 0, 1), "the default palette colours %s" % role)
