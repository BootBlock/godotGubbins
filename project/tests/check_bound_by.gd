## "Bound by", through its binding. The regressions each check catches: a text that shows the wrong figure, rounds
## differently from the GDScript judgement it ports ("GPU: 15.0 of 16.7 ms", the cap's rate rather than its interval,
## the card's share rounded to a whole percent), or does not name a host row by its label; a judgement through the
## binding that disagrees with the native rules (a host row, a memory shortfall read from the host's dictionary); a
## host's frame cap name that is not asked; and a "Bound by" figure missing from the catalogue or the Overview preset.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
## The frame the budget targets in these checks, in milliseconds: 60 frames a second.
const TARGET_MS := 1000.0 / 60.0
const GIB := 1024 * 1024 * 1024
const FULL_LAYOUT := "res://addons/gubbins/layouts/full.tres"


## A host that names its cap itself.
class CapHost extends GubbinsHost:
	func _frame_cap_name() -> String:
		return "the display"


func run(checks: Checks, _tree: SceneTree) -> void:
	_check_texts(checks)
	_check_judgements(checks)
	_check_host_seam(checks)
	_check_catalogue(checks)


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
