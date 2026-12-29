## The scripted scenes that prove the core rule pack: one scene a rule, each a modest cause of its rule, and a clean
## scene that causes none. A scene is a proof, never a stress test. Each scene's header says how it is sized: a scene
## whose rule reads a count or a rate is sized from the rule's threshold (the derivation is in the scene); a scene whose
## rule reads a time or the GPU is a chosen cause, not derived (no threshold in milliseconds maps to a scene's size on
## every machine), which only the windowed run shows crosses its threshold.
##
## A proof whose rule reads only counts and settings runs headless in the checks (`tests/check_diagnose_scenes.gd`),
## where it is deterministic; one whose rule reads a time or a figure of the GPU runs windowed, for the proof horizon,
## in `run_proofs.gd`, the deferred measurement of a release.
extends RefCounted

## The clean scene, which no rule may fire on.
const CLEAN := "res://diagnose/clean.tscn"
## The scene whose rule takes a minute and a half. It runs for GROWTH_WINDOWS in run_proofs.gd, as the clean scene does, and
## with times of the check's own in `tests/check_diagnose_scenes.gd`.
const GROWTH := "res://diagnose/memory_growth.tscn"
## The scene of a machine that is almost out of memory, which that check also runs with times of its own.
const PRESSURE := "res://diagnose/memory_pressure.tscn"
## MEM-GROWTH-001's slope over 30 s is first known at window 31, and must then hold for 60 windows (31 to 90).
const GROWTH_WINDOWS := 93
## The budgets the windowed proofs run against: the shipped budgets with the GPU's and each part's time budget (process,
## physics, draw, work, render CPU) halved or lower, so the modest scenes cross them on a desktop and the clean scene
## stays far below them. The frame budget is kept at 16.67 ms, the frame a 60 Hz game targets, which "Bound by" judges
## against and GPU-COMPILE-001's cost reads.
const PROOF_BUDGETS := "res://diagnose/proof_budgets.tres"

## The rules with no scene. The system sets the budget of the video memory, and only a full graphics card passes it. The
## commit memory is unknown on most Linux systems.
const NO_SCENE: Array[String] = ["MEM-VIDEO-001", "MEM-COMMIT-001"]

## Each proof: its scene, the rules it must fire, and whether it runs headless (its rules read only counts and
## settings). Every scene runs for the proof horizon (HORIZON_WINDOWS), headless or windowed, or for its own `windows`.
const PROOFS: Array[Dictionary] = [
	{"scene": "res://diagnose/script_heavy.tscn", "fires": ["CPU-SCRIPT-001"], "headless": false},
	{"scene": "res://diagnose/nodes_processing.tscn", "fires": ["CPU-NODES-001"], "headless": true},
	{"scene": "res://diagnose/pipeline_compiles.tscn", "fires": ["GPU-COMPILE-001"], "headless": false},
	{"scene": "res://diagnose/draw_calls.tscn", "fires": ["CPU-DRAWCALLS-001"], "headless": false},
	{"scene": "res://diagnose/shadows.tscn", "fires": ["GPU-SHADOW-001"], "headless": false},
	{"scene": "res://diagnose/overdraw.tscn", "fires": ["GPU-FILL-001"], "headless": false},
	{"scene": "res://diagnose/global_illumination.tscn", "fires": ["GPU-GI-001"], "headless": false},
	{"scene": "res://diagnose/physics_jitter.tscn", "fires": ["PHYS-JITTER-001"], "headless": true},
	{"scene": "res://diagnose/physics_cost.tscn", "fires": ["PHYS-COST-001"], "headless": false},
	{"scene": "res://diagnose/leak.tscn", "fires": ["MEM-LEAK-001"], "headless": true},
	{"scene": "res://diagnose/log_volume.tscn", "fires": ["CPU-LOG-001"], "headless": true},
	{"scene": "res://diagnose/idle_log.tscn", "fires": ["CPU-LOG-002"], "headless": true},
	{"scene": GROWTH, "fires": ["MEM-GROWTH-001"], "headless": false, "windows": GROWTH_WINDOWS},
	{"scene": PRESSURE, "fires": ["MEM-PRESSURE-001"], "headless": false},
]

## Each render info figure and the pass and kind of count it reads of the main view.
const RENDER_PASSES := {
	"visible_draw_calls": [RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE,
			RenderingServer.VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME],
	"visible_primitives": [RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE,
			RenderingServer.VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME],
	"shadow_draw_calls": [RenderingServer.VIEWPORT_RENDER_INFO_TYPE_SHADOW,
			RenderingServer.VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME],
	"shadow_primitives": [RenderingServer.VIEWPORT_RENDER_INFO_TYPE_SHADOW,
			RenderingServer.VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME],
}
## The scene whose visible and shadow passes both draw, where the render passes are told apart.
const SHADOWS := "res://diagnose/shadows.tscn"

## The proof horizon: the diagnose windows every proof scene and the clean scene run, headless and windowed, past the
## last window at which any rule of the core pack can first be raised, so "it fires its rules and nothing else" (and the
## clean scene's "nothing") covers every rule on every scene. The last is MEM-LEAK-001: its slope over 5 s needs six
## windows' values, so it is first known at window 6, and it must then hold for 20 windows (6 to 25), so a cause present
## from the start raises it at window 25, or 26 where a frame ended window 5 late (MEM-GROWTH-001 is later still, and has
## GROWTH_WINDOWS); every other core rule is raised by
## window 3 (a 3 s sustain window, or a 1 s slope held for 2 s) or, for the two log rules, by window 8, and the
## census's walk (every 2 s) and "Bound by" (2.5 s) are read well before. It is counted in windows, not in seconds: a
## frame longer than a window makes one window of it, so a busy machine has fewer windows than seconds.
const HORIZON_WINDOWS := 28
## The most seconds that the horizon may take. A diagnosis past it does not evaluate.
const HORIZON_LIMIT_SECONDS := 600.0


## Waits until `diagnosis`, which is held, has evaluated `windows`, and answers whether it did.
static func watch(tree: SceneTree, diagnosis: GubbinsDiagnosis, windows := HORIZON_WINDOWS) -> bool:
	var started := Time.get_ticks_usec()
	while diagnosis.get_window_count() < windows:
		if Time.get_ticks_usec() - started > HORIZON_LIMIT_SECONDS * 1_000_000.0:
			return false
		await tree.process_frame
	return true


## The rules of the core pack in its order: those that the proofs fire, headless ones only when `headless`, else also those
## with no scene.
static func rule_ids(headless: bool) -> PackedStringArray:
	var ids := PackedStringArray()
	for proof: Dictionary in PROOFS:
		if proof["headless"] or not headless:
			ids.append_array(PackedStringArray(proof["fires"]))
	if not headless:
		ids.append_array(PackedStringArray(NO_SCENE))
	return ids


## The verdict of one scene's run: the rules it had to fire and did not (`missed`), and the rules it fired that it had
## not to (`false_fires`), each once, in its own order. A scene passes when both are empty.
static func verdict(fires: PackedStringArray, fired: PackedStringArray) -> Dictionary:
	var missed := PackedStringArray()
	for id in fires:
		if not fired.has(id):
			missed.append(id)
	var false_fires := PackedStringArray()
	for id in fired:
		if not fires.has(id) and not false_fires.has(id):
			false_fires.append(id)
	return {"missed": missed, "false_fires": false_fires, "passed": missed.is_empty() and false_fires.is_empty()}


## A diagnosis, of its own probes, of one rule that fires at once (`trigger` is always true) and captures `evidence`:
## how a check or the windowed run reads the live figures through the path a rule reads them by.
static func evidence_diagnosis(trigger: String, evidence: PackedStringArray) -> GubbinsDiagnosis:
	var rule := GubbinsRule.new()
	rule.id = "TEST-EVIDENCE-001"
	rule.trigger = trigger
	rule.evidence = evidence
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = GubbinsProbes.new()
	diagnosis.rules = [rule] as Array[GubbinsRule]
	return diagnosis


## The values of the live figures `ids` now, by id, read through a diagnosis evaluated once (empty where it raised
## nothing). Figures that need a probe held over time (a frame's mean, a census count) read unmeasured here.
static func figures_now(ids: PackedStringArray) -> Dictionary:
	var diagnosis := evidence_diagnosis("sdfgi >= 0", ids)
	var raised: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	diagnosis.evaluate(1_000_000)
	return raised[0].get_evidence() if not raised.is_empty() else {}
