## XR: the headset's figures where no headset is. The regressions each check catches: a class or a method not
## registered; the library loaded at the core level in a project that measures no headset, which ends its hot reload; the
## library loaded too late to register its OpenXR wrapper in one that does; a figure that shows a number with no headset,
## or names the wrong reason; frames recorded with nothing to record; and a budget or a frame cap taken from a headset
## that is not there.
## Run with `-- --xr-off` (and `gubbins/modules/xr/enabled=false` in override.cfg) to check the switched-off module, and
## with `--xr-mode off -- --xr-on` (and `gubbins/xr/enabled=true` and `xr/openxr/enabled=true` in override.cfg) to check
## a project that measures a headset, with none there. A real session needs a headset (docs/xr.md, "The proofs").
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const EXTENSION_PATH := "res://addons/gubbins/gubbins.gdextension"
const METHODS := ["get_ids", "is_available", "get_value", "get_reason_code", "get_reason", "is_measuring", "is_recording",
		"get_session", "get_foveation", "get_foveation_text"]
const IDS := ["xr.wait", "xr.render_submit", "xr.period", "xr.refresh", "xr.interval", "xr.lead", "xr.late_frames",
		"xr.late_refreshes", "xr.should_render"]


func run(checks: Checks, tree: SceneTree) -> void:
	var arguments := OS.get_cmdline_user_args()
	var off := arguments.has("--xr-off")
	var measures := arguments.has("--xr-on")
	for method: String in METHODS:
		checks.expect(ClassDB.class_has_method("GubbinsXR", method), "GubbinsXR.%s is bound" % method)
	checks.expect(ProjectSettings.has_setting("gubbins/xr/enabled"), "the setting gubbins/xr/enabled is declared")
	checks.expect_eq(GubbinsModules.is_enabled("xr"), not off, "XR runs as its switch says")
	checks.expect_eq(GubbinsXR.is_measuring(), measures, "a headset is measured only where the project asks")

	var level := GDExtensionManager.get_extension(EXTENSION_PATH).get_minimum_library_initialization_level()
	checks.expect_eq(level, GDExtension.INITIALIZATION_LEVEL_CORE if measures else
			GDExtension.INITIALIZATION_LEVEL_SCENE, "the library's lowest level")

	var reason := GubbinsXR.REASON_MEASURE_OFF
	if off:
		reason = GubbinsXR.REASON_MODULE_OFF
	elif measures:
		reason = GubbinsXR.REASON_NO_SESSION
	checks.expect_eq(Array(GubbinsXR.get_ids()), IDS, "every figure is listed")
	for id: String in IDS:
		checks.expect(is_nan(GubbinsXR.get_value(id)), "%s has no value with no headset" % id)
		checks.expect(not GubbinsXR.is_available(id), "%s is not available" % id)
		checks.expect_eq(GubbinsXR.get_reason_code(id), reason, "%s says why" % id)
		checks.expect(not GubbinsXR.get_reason(id).is_empty(), "%s says why in words" % id)
		checks.expect_eq(GubbinsFigures.get_missing_module(id), "xr" if off else "", "%s's missing module" % id)
	checks.expect_eq(GubbinsXR.get_reason_code("xr.none"), -1, "an id that is no headset's has no reason")
	checks.expect(GubbinsXR.get_session().is_empty(), "there is no session")
	checks.expect_eq(GubbinsXR.get_foveation(), GubbinsXR.FOVEATION_UNKNOWN, "foveation is not known")

	await Checks.frames(tree, 3)
	checks.expect(not GubbinsXR.is_recording(), "nothing is recorded while nothing is held")
	var host := GubbinsHost.new()
	var shipped: GubbinsBudget = load("res://addons/gubbins/budgets/default.tres")
	checks.expect_eq(host.budget("frame_ms", "default"), shipped.get_budget("frame_ms", "default"),
			"the frame's budget is the project's with no headset")
	checks.expect(host.frame_cap_name() != host.translate("the headset"), "no headset holds the frame")
