## "Bound by", through its binding. The regressions each check catches: a text that shows the wrong figure, rounds
## differently from the GDScript judgement it ports ("GPU: 15.0 of 16.7 ms", the cap's rate rather than its interval,
## the card's share rounded to a whole percent), or does not name a host row by its label; a judgement through the
## binding that disagrees with the native rules (a host row, a memory shortfall read from the host's dictionary); a
## host's frame cap name that is not asked; a "Bound by" figure missing from the catalogue or the Overview preset while
## Diagnose runs; and, with Diagnose switched off (`-- --diagnose-off`), a "Bound by" figure still in the catalogue, an
## id of it taken for one no one knows, or a board that shows its row or holds anything for it.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
## The frame the budget targets in these checks, in milliseconds: 60 frames a second.
const TARGET_MS := 1000.0 / 60.0
const GIB := 1024 * 1024 * 1024
const FULL_LAYOUT := "res://addons/gubbins/layouts/full.tres"


## A source of one row spent inside the process step: a host row "Bound by" reads.
class HostRowSource extends GubbinsSource:
	func _get_rows() -> Array[GubbinsRowSpec]:
		var row := GubbinsRowSpec.new()
		row.id = &"streaming"
		row.label_key = &"Streaming"
		row.unit = GubbinsRowSpec.UNIT_MILLISECONDS
		row.frame_part = GubbinsRowSpec.FRAME_PART_PROCESS
		return [row]

	func _sample(_now_usec: int) -> PackedFloat64Array:
		return PackedFloat64Array([1.0])


## A host that names its cap itself.
class CapHost extends GubbinsHost:
	func _frame_cap_name() -> String:
		return "the display"


## A host that holds each frame to `FPS`, by something with a long name.
class LongCapHost extends GubbinsHost:
	const FPS := 30
	const NAME := "the limit of the remote display that somebody looks at from another room of the house"

	func _frame_cap_ms() -> float:
		return 1000.0 / FPS

	func _frame_cap_name() -> String:
		return NAME


func run(checks: Checks, tree: SceneTree) -> void:
	_check_texts(checks)
	_check_judgements(checks)
	_check_host_seam(checks)
	var diagnose_off := OS.get_cmdline_user_args().has("--diagnose-off")
	if diagnose_off:
		_check_catalogue_off(checks)
	else:
		_check_catalogue(checks)
	if not OS.get_cmdline_user_args().has("--redline-off"):
		await _check_board_row(checks, tree, not diagnose_off)
		if not diagnose_off:
			await _check_long_text(checks, tree)


## A judgement fed one sample at time zero.
func _fed(frame_ms: float, physics_ms: float, process_ms: float, draw_ms: float, gpu_ms: float) -> GubbinsBoundBy:
	var bound := GubbinsBoundBy.new()
	bound.add(0, frame_ms, physics_ms, process_ms, draw_ms, gpu_ms)
	return bound


func _check_texts(checks: Checks) -> void:
	var bound := _fed(16.7, 0.5, 1.0, 1.0, 15.0)
	checks.expect_eq(bound.describe(GubbinsBoundBy.CAUSE_NONE), "Measuring", "nothing judged yet reads Measuring")
	checks.expect_eq(bound.describe(GubbinsBoundBy.CAUSE_GPU), "GPU: 15.0 of 16.7 ms",
			"the GPU's mean against the frame's")
	checks.expect_eq(bound.describe(GubbinsBoundBy.CAUSE_CAPPED, 1000.0 / 144.0, "VSync"), "Held by VSync at 144 FPS",
			"the cap's rate, not its interval")
	bound.judge(TARGET_MS, 0.0, {"system_shortfall": 1, "available_bytes": GIB / 2})
	checks.expect_eq(bound.describe(GubbinsBoundBy.CAUSE_MEMORY), "Memory: 0.5 GB available",
			"the memory left to allocate, as the host gave it")
	bound.judge(TARGET_MS, 0.0, {"video_shortfall": 1, "video_used_bytes": 7 * GIB + GIB / 2, "video_bytes": 8 * GIB})
	checks.expect_eq(bound.describe(GubbinsBoundBy.CAUSE_VIDEO_MEMORY), "Video memory 94% full",
			"the card's share in use, rounded to a whole percent")
	bound.judge(TARGET_MS, 0.0, {"video_shortfall": GIB})
	checks.expect_eq(bound.describe(GubbinsBoundBy.CAUSE_VIDEO_MEMORY), "Video memory: 1.0 GB short",
			"a shortfall alone, where the host gives no card figures")
	var waiting := _fed(35.9, 1.0, 6.0, 2.0, 4.0)
	checks.expect_eq(waiting.judge(TARGET_MS, 0.0), GubbinsBoundBy.CAUSE_WAITING, "little work in a long frame waits")
	checks.expect_eq(waiting.describe(GubbinsBoundBy.CAUSE_WAITING), "Waiting: work 9.0 of 35.9 ms",
			"the work's sum against the frame")
	var parts := _fed(20.0, 12.0, 3.0, 2.0, 4.0)
	checks.expect_eq(parts.describe(GubbinsBoundBy.CAUSE_PHYSICS), "Physics: 12.0 of 20.0 ms", "the physics text")
	checks.expect_eq(parts.describe(GubbinsBoundBy.CAUSE_PROCESS), "Game logic: 3.0 of 20.0 ms", "the process text")
	checks.expect_eq(parts.describe(GubbinsBoundBy.CAUSE_DRAW), "CPU rendering: 2.0 of 20.0 ms", "the draw text")


func _check_judgements(checks: Checks) -> void:
	var streaming := GubbinsBoundBy.new()
	streaming.set_host_rows(PackedStringArray(["Streaming"]), PackedInt32Array([GubbinsRowSpec.FRAME_PART_PROCESS]))
	streaming.add(0, 20.0, 2.0, 12.0, 3.0, 4.0, PackedFloat64Array([6.0]))
	checks.expect_eq(streaming.judge(TARGET_MS, 0.0), GubbinsBoundBy.CAUSE_HOST,
			"a host row half the process step is the step's cost")
	checks.expect_eq(streaming.get_host_row(), 0, "the host row named is the first")
	checks.expect_eq(streaming.describe(GubbinsBoundBy.CAUSE_HOST), "Streaming: 6.0 of 20.0 ms",
			"the host row by its label, its mean against the frame's")
	var slow := _fed(30.0, 1.0, 20.0, 5.0, 10.0)
	checks.expect_eq(slow.judge(TARGET_MS, 0.0, {"system_shortfall": 1}), GubbinsBoundBy.CAUSE_MEMORY,
			"a shortfall in the host's dictionary is memory's")
	checks.expect_eq(slow.judge(TARGET_MS, 0.0, {"system_shortfall": 0, "video_shortfall": 0}),
			GubbinsBoundBy.CAUSE_PROCESS, "no shortfall, no memory")
	var capped := _fed(7.0, 0.5, 1.0, 1.0, 6.8)
	checks.expect_eq(capped.judge(TARGET_MS, 1000.0 / 144.0), GubbinsBoundBy.CAUSE_CAPPED, "a held frame is the cap's")
	checks.expect(not capped.is_due(GubbinsBoundBy.WINDOW_USEC - 1) and capped.is_due(GubbinsBoundBy.WINDOW_USEC),
			"the window closes 2.5 seconds after its first sample")
	capped.restart()
	checks.expect_eq(capped.get_sample_count(), 0, "a restart forgets the samples")


func _check_host_seam(checks: Checks) -> void:
	checks.expect_eq(CapHost.new().frame_cap_name(), "the display", "a host names its cap itself")
	var named := GubbinsHost.new().frame_cap_name()
	checks.expect(named == "VSync" or named == "the frame cap", "the default host names its cap (%s)" % named)
	var row := GubbinsRowSpec.new()
	checks.expect_eq(row.frame_part, GubbinsRowSpec.FRAME_PART_NONE, "a row is inside no part of the frame by default")


func _check_catalogue(checks: Checks) -> void:
	checks.expect_eq(GubbinsFigures.describe("bound_by").get("kind"), "text", "bound_by is a text figure")
	checks.expect_eq(GubbinsFigures.get_missing_module("bound_by"), "", "Bound by misses no module while Diagnose runs")
	checks.expect(GubbinsFigures.has("bound_by.gpu") and GubbinsFigures.has("bound_by.host"),
			"each cause of Bound by is a figure")
	checks.expect(not GubbinsFigures.has("bound_by.nothing"), "an unknown cause is no figure")
	checks.expect(GubbinsFigures.get_ids().has("bound_by.waiting"), "the causes are listed")
	checks.expect(GubbinsFigures.has("budget.frame_ms"), "a budget is a figure")
	checks.expect(GubbinsFigures.has("physics_interpolation") and GubbinsFigures.has("physics_ticks"),
			"the engine's physics settings are figures")
	var layout: GubbinsLayout = load(FULL_LAYOUT)
	var overview: GubbinsLayoutTab = layout.tabs[0] if layout != null and not layout.tabs.is_empty() else null
	checks.expect(overview != null and overview.items.has("bound_by"), "the Overview shows Bound by")
	Performance.add_custom_monitor(&"checks/answer", func() -> int: return 42)
	checks.expect(GubbinsFigures.has("checks/answer"), "a custom monitor is a figure by its name")
	checks.expect(GubbinsFigures.get_ids().has("checks/answer"), "a custom monitor is listed")
	Performance.remove_custom_monitor(&"checks/answer")
	checks.expect(not GubbinsFigures.has("checks/answer"), "a removed monitor is no longer a figure")


## With Diagnose off, its figures are out of the catalogue, and known as its own rather than as no one's.
func _check_catalogue_off(checks: Checks) -> void:
	checks.expect(not GubbinsFigures.has("bound_by") and not GubbinsFigures.has("bound_by.gpu"),
			"Bound by is no figure while Diagnose is off")
	checks.expect(not GubbinsFigures.get_ids().has("bound_by"), "Bound by is not listed while Diagnose is off")
	checks.expect(GubbinsFigures.get_missing_module("bound_by") == "diagnose" and
			GubbinsFigures.get_missing_module("bound_by.gpu") == "diagnose",
			"Bound by and its causes are known as Diagnose's while it is off")
	checks.expect_eq(GubbinsFigures.get_missing_module("not_a_figure"), "", "an unknown id is no module's")
	checks.expect_eq(GubbinsFigures.get_missing_module("fps"), "", "a core figure misses no module")


## A board that shows Bound by: with Diagnose running, its row shows and holds the sampler, the render time and the
## host rows' source; with Diagnose off, the row is left out (an unknown id beside it is still shown) and nothing is
## held for it. The full layout's Overview, which names Bound by, shows a row fewer with Diagnose off.
func _check_board_row(checks: Checks, tree: SceneTree, diagnose_on: bool) -> void:
	var source := HostRowSource.new()
	GubbinsFigures.register_source(&"bound_by_check", source)
	var probes := GubbinsProbes.new()
	var pins := GubbinsPins.new()
	pins.ids = PackedStringArray(["bound_by", "no_such_figure"])
	var overlay := GubbinsOverlay.new()
	overlay.pins = pins
	overlay.probes = probes
	tree.root.add_child(overlay)
	await Checks.frames(tree, 2)
	if diagnose_on:
		checks.expect_eq(overlay.get_row_count(), 2, "a board shows Bound by and the unknown id while Diagnose runs")
		checks.expect(probes.is_sampler_on() and probes.get_render_time_viewport_count() == 1 and source.is_shown(),
				"a shown Bound by row holds the sampler, the render time and the host rows' source")
	else:
		checks.expect_eq(overlay.get_row_count(), 1,
				"a board leaves Bound by out, and shows the unknown id, with Diagnose off")
		checks.expect(not probes.is_any_on() and not source.is_shown(),
				"a board holds nothing for Bound by with Diagnose off")
	overlay.free()
	GubbinsFigures.unregister_source(&"bound_by_check")

	var layout: GubbinsLayout = load(FULL_LAYOUT)
	var overview: GubbinsLayoutTab = layout.tabs[0]
	var panel := GubbinsPanelView.new()
	panel.probes = GubbinsProbes.new()
	panel.size = Vector2(420, 640)
	tree.root.add_child(panel)
	await Checks.frames(tree, 2)
	checks.expect_eq(panel.get_row_count(), overview.items.size() - (0 if diagnose_on else 1),
			"the Overview shows every row it names, less Bound by with Diagnose off")
	panel.free()


## A long verdict goes below its label and is cut there. It does not widen the panel, and the tooltip has all of it.
func _check_long_text(checks: Checks, tree: SceneTree) -> void:
	GubbinsHost.install(LongCapHost.new())
	var fps_before := Engine.max_fps
	Engine.max_fps = LongCapHost.FPS
	var tab := GubbinsLayoutTab.new()
	tab.title_key = &"Long"
	tab.items = ["bound_by", "no_such_figure"]
	var tabs: Array[GubbinsLayoutTab] = [tab]
	var layout := GubbinsLayout.new()
	layout.tabs = tabs
	var panel := GubbinsPanelView.new()
	panel.layout = layout
	panel.probes = GubbinsProbes.new()
	panel.size = Vector2(420, 320)
	tree.root.add_child(panel)
	await Checks.frames(tree, 2)
	var before := panel.get_combined_minimum_size().x
	var place := _place_of_tooltip(panel, LongCapHost.NAME)
	var until := Time.get_ticks_usec() + 3 * GubbinsBoundBy.WINDOW_USEC
	while place == Vector2.ZERO and Time.get_ticks_usec() < until:
		await tree.process_frame
		place = _place_of_tooltip(panel, LongCapHost.NAME)
	checks.expect(place != Vector2.ZERO, "the tooltip has the whole of a verdict that the panel cuts")
	await Checks.frames(tree, 4)
	checks.expect_eq(panel.get_combined_minimum_size().x, before, "a long verdict does not widen the panel")
	checks.expect_eq(panel.size.x, 420.0, "and the panel keeps the width it was given")
	var pitch := 24.0
	checks.expect(panel.get_tooltip(place + Vector2(0, pitch)).contains(LongCapHost.NAME),
			"a long verdict has a line of its own, below its label")
	panel.size.x = 1600.0
	await Checks.frames(tree, 4)
	checks.expect(not panel.get_tooltip(place).contains(LongCapHost.NAME), "a panel that is wide enough cuts nothing")
	panel.free()
	Engine.max_fps = fps_before
	GubbinsHost.install(null)


## The first place from the top of `panel` whose tooltip has `text`, or zero for none.
func _place_of_tooltip(panel: GubbinsPanelView, text: String) -> Vector2:
	for y in range(0, int(panel.size.y), 4):
		if panel.get_tooltip(Vector2(100, y)).contains(text):
			return Vector2(100, y)
	return Vector2.ZERO
