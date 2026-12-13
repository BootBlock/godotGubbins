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
	checks.expect(is_nan(default_host.budget(&"frame_ms", &"default")), "the default host knows no budget")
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
