## The core rule pack, each rule fed scripted figures. The regressions each check catches: a core rule that does not
## load, or loads with a fault; a rule that fires on the clean figures; a rule that does not fire on figures that model
## its cause, or fires before or after its sustain window has held; a rule a single window's spike fires; a rule that
## does not resolve once its cause goes; a cost that is not the excess its rule documents; and the proofs' verdict
## (proofs.gd), which must name every rule a scene missed and every rule it fired that it had not to.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Proofs := preload("res://diagnose/proofs.gd")
## The rules whose cost the engine cannot tell.
const NO_COST: Array[String] = ["CPU-LOG-001", "MEM-PRESSURE-001", "MEM-VIDEO-001", "MEM-COMMIT-001"]
const CORE_PACK := "res://addons/gubbins/rules/core"
const SECOND := 1_000_000
## The windows a rule is fed for: past the slowest rule's slope window and sustain window together.
const WINDOWS := 100
## The window a spike falls in.
const SPIKE_WINDOW := 10

## Every figure the core pack reads, each well within its budget: a game with no problem.
const CLEAN := {
	"process.mean": 1.0, "process.p99": 2.0, "budget.process_ms": 4.0,
	"nodes_processing": 50, "nodes_physics_processing": 0, "budget.nodes_processing": 1000,
	"compiles_draw": 10, "compiles_specialisation": 30, "frame.worst": 12.0, "budget.frame_ms": 16.67,
	"draw_calls": 300, "objects_drawn": 300, "primitives": 100000, "draw.mean": 1.0, "budget.draw_calls": 2000,
	"budget.draw_ms": 4.0, "bound_by.gpu": 0, "budget.primitives": 2000000,
	"gpu": 5.0, "budget.gpu_ms": 12.0, "shadow_lights": 1, "shadow_draw_calls": 50, "shadow_primitives": 20000,
	"visible_primitives": 100000, "render_pixels": 1920 * 1080,
	"sdfgi": 0, "volumetric_fog": 0, "ssil": 0, "voxel_gi": 0, "gpu_integrated": 0,
	"physics_interpolation": 1, "physics_ticks": 60, "physics_step": 1000.0 / 60.0, "frame_cap": 1000.0 / 60.0, "max_physics_steps": 8,
	"physics.mean": 0.5, "budget.physics_ms": 4.0, "physics_3d_active": 5, "physics_3d_pairs": 10,
	"physics_3d_islands": 3, "physics_2d_active": 0, "physics_2d_pairs": 0,
	"orphan_nodes": 10, "resources": 500, "objects": 5000, "nodes": 300, "static_memory": 100_000_000,
	"log.per_second": 1.0, "log.per_frame": 0.1, "log.idle_hooks": 0,
	"machine_physical_free": 9_000_000_000, "machine_physical": 16_000_000_000, "budget.machine_physical_free_bytes": 536_870_912,
	"machine_commit_free": 30_000_000_000, "machine_commit_limit": 40_000_000_000, "budget.machine_commit_free_bytes": 536_870_912,
	"counter.video_memory_used": 2_000_000_000, "counter.video_memory_budget": 7_000_000_000,
	"counter.video_memory_total": 8_000_000_000, "texture_memory": 1_500_000_000, "buffer_memory": 400_000_000,
}


## Each rule's case: the figures of its cause over CLEAN (`cause`, by window from 1), the window it must raise at,
## the cost its finding must carry, the figures of a one-window spike (`spike`, by window), and the figures once the
## cause has gone (`after`, by window, counted on from the last window of the cause), which must resolve it within
## `resolve_within` windows. A rule whose trigger is a plain level gives only `level`: its cause is that level, its
## spike that level in one window, and its cause gone the clean figures.
static func cases() -> Array[Dictionary]:
	return [
		{"id": "CPU-SCRIPT-001", "level": {"process.mean": 6.0}, "raises_at": 3, "cost": 2.0},
		{"id": "CPU-NODES-001", "level": {"nodes_processing": 1500}, "raises_at": 3, "cost": 0.5},
		{"id": "GPU-COMPILE-001", "raises_at": 3, "cost": 40.0 - 16.67, "resolve_within": 2,
			"cause": func(window: int) -> Dictionary: return {"compiles_draw": 10 + 2 * window, "frame.worst": 40.0},
			"spike": func(window: int) -> Dictionary: return {"compiles_draw": 10 if window < SPIKE_WINDOW else 13},
			"after": func(_window: int) -> Dictionary: return {"compiles_draw": 10 + 2 * 3}},
		{"id": "CPU-DRAWCALLS-001", "level": {"draw_calls": 3000, "draw.mean": 6.0}, "raises_at": 3, "cost": 2.0},
		{"id": "GPU-SHADOW-001", "level": {"gpu": 16.0, "shadow_primitives": 300000, "visible_primitives": 100000},
			"raises_at": 3, "cost": 4.0 * 300000.0 / 400000.0},
		{"id": "GPU-FILL-001", "level": {"gpu": 16.0}, "raises_at": 3, "cost": 4.0},
		{"id": "GPU-GI-001", "level": {"gpu": 16.0, "sdfgi": 1}, "raises_at": 3, "cost": 4.0},
		{"id": "PHYS-JITTER-001", "level": {"physics_interpolation": 0, "frame_cap": 1000.0 / 144.0}, "raises_at": 3,
			"cost": 0.0},
		{"id": "PHYS-COST-001", "level": {"physics.mean": 6.0}, "raises_at": 3, "cost": 2.0},
		# Its slope fills its six values at the sixth window, then holds for 20 seconds.
		{"id": "MEM-LEAK-001", "raises_at": 25, "cost": 0.0, "resolve_within": 30,
			"cause": func(window: int) -> Dictionary: return {"orphan_nodes": 10 + window},
			"spike": func(window: int) -> Dictionary: return {"orphan_nodes": 210 if window == SPIKE_WINDOW else 10},
			"after": func(_window: int) -> Dictionary: return {"orphan_nodes": 10 + 25}},
		{"id": "CPU-LOG-001", "level": {"log.per_second": 30.0, "log.per_frame": 0.5}, "raises_at": 5, "cost": NAN,
				"places": ["res://spawner.gd:12: about 80% of the messages", "res://enemy.gd:40: about 20% of the messages"]},
		{"id": "CPU-LOG-002", "level": {"log.idle_hooks": 200}, "raises_at": 6, "cost": 0.2,
				"places": ["res://enemy.gd:41: _process does nothing while trace is off (nodes: 200)"]},
		# Its slope fills its 31 values at the 31st window, then holds for 60 seconds. The spike is one load, which stays.
		{"id": "MEM-GROWTH-001", "raises_at": 90, "cost": 0.0, "resolve_within": 90,
			"cause": func(window: int) -> Dictionary: return {"static_memory": 100_000_000 + 60_000 * window},
			"spike": func(window: int) -> Dictionary: return {
					"static_memory": 100_000_000 if window < SPIKE_WINDOW else 150_000_000},
			"after": func(_window: int) -> Dictionary: return {"static_memory": 100_000_000 + 60_000 * 90}},
		{"id": "MEM-PRESSURE-001", "level": {"machine_physical_free": 300_000_000}, "raises_at": 5, "cost": NAN},
		# With much free RAM.
		{"id": "MEM-COMMIT-001", "level": {"machine_commit_free": 300_000_000}, "raises_at": 5, "cost": NAN},
		{"id": "MEM-VIDEO-001", "level": {"counter.video_memory_used": 8_100_000_000}, "raises_at": 5, "cost": NAN},
	]


func run(checks: Checks, _tree: SceneTree) -> void:
	if OS.get_cmdline_user_args().has("--diagnose-off"):
		return
	var rules := _core_rules(checks)
	for case: Dictionary in cases():
		var rule: GubbinsRule = rules.get(case["id"])
		checks.expect(rule != null, "the core pack has %s" % case["id"])
		if rule != null:
			_check_rule(checks, rule, case)
	_check_verdict(checks)


## The core pack's rules by id, each checked to load from its own file with no fault.
static func _core_rules(checks: Checks) -> Dictionary:
	var rules := {}
	var files := ResourceLoader.list_directory(CORE_PACK)
	files.sort()
	for file in files:
		var rule := load(CORE_PACK.path_join(file)) as GubbinsRule
		checks.expect(rule != null, "%s is a rule" % file)
		if rule != null:
			checks.expect(rule.version == 1 and not String(rule.guidance_id).is_empty() and
					rule.cost.is_empty() == NO_COST.has(rule.id), "%s has its version, a guidance id and a cost if it can be told" % rule.id)
			rules[rule.id] = rule
	checks.expect_eq(PackedStringArray(rules.keys()), Proofs.rule_ids(false),
			"the core pack holds the fifteen rules, in order")
	return rules


## A diagnosis of `rule` alone over scripted figures, wherever it runs (its renderers are checked by the filter's own
## checks; here only its trigger and cost are), and the windows it raised and resolved at, appended to `raised` and
## `resolved`.
static func _diagnosis_of(checks: Checks, rule: GubbinsRule, raised: Array[int],
		resolved: Array[int]) -> GubbinsDiagnosis:
	var anywhere: GubbinsRule = rule.duplicate()
	anywhere.renderers = PackedStringArray()
	anywhere.platforms = PackedStringArray()
	var diagnosis := GubbinsDiagnosis.new()
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = CLEAN
	diagnosis.metrics = metrics
	diagnosis.rules = [anywhere] as Array[GubbinsRule]
	checks.expect(diagnosis.get_problems().is_empty() and diagnosis.get_rule_ids() == PackedStringArray([rule.id]),
			"%s loads over the figures it reads (%s)" % [rule.id, diagnosis.get_problems()])
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
		raised.append(int(finding.get_raised_usec() / SECOND)))
	diagnosis.finding_resolved.connect(func(finding: GubbinsFinding) -> void:
		resolved.append(int(finding.get_resolved_usec() / SECOND)))
	return diagnosis


## Feeds `diagnosis` CLEAN with the figures `figures` gives at `window`, and evaluates that window.
static func _feed(diagnosis: GubbinsDiagnosis, window: int, figures: Dictionary) -> void:
	var values := CLEAN.duplicate()
	values.merge(figures, true)
	diagnosis.metrics.values = values
	diagnosis.evaluate(window * SECOND)


func _check_rule(checks: Checks, rule: GubbinsRule, case: Dictionary) -> void:
	var id: String = case["id"]
	var level: Dictionary = case.get("level", {})
	var cause: Callable = case.get("cause", func(_window: int) -> Dictionary: return level)
	var spike: Callable = case.get("spike", func(window: int) -> Dictionary:
		return level if window == SPIKE_WINDOW else {})
	var after: Callable = case.get("after", func(_window: int) -> Dictionary: return {})
	var raises_at: int = case["raises_at"]

	var raised: Array[int] = []
	var resolved: Array[int] = []
	var diagnosis := _diagnosis_of(checks, rule, raised, resolved)
	for window in range(1, WINDOWS + 1):
		_feed(diagnosis, window, {})
	checks.expect(raised.is_empty(), "%s stays quiet on the clean figures" % id)

	raised.clear()
	diagnosis = _diagnosis_of(checks, rule, raised, resolved)
	for window in range(1, raises_at + 1):
		_feed(diagnosis, window, cause.call(window))
	checks.expect_eq(raised, [raises_at] as Array[int], "%s raises once its cause has held for its sustain window" % id)
	var findings := diagnosis.get_findings()
	var cost := findings[0].get_cost_ms() if findings.size() == 1 else INF
	checks.expect(is_nan(cost) if is_nan(case["cost"]) else is_equal_approx(cost, case["cost"]),
			"%s costs %s ms (%s)" % [id, case["cost"], cost])
	var resolve_within: int = case.get("resolve_within", raises_at)
	for window in range(raises_at + 1, raises_at + resolve_within + 1):
		_feed(diagnosis, window, after.call(window))
	checks.expect(resolved.size() == 1 and resolved[0] > raises_at + 1,
			"%s resolves once its cause has gone for its sustain window, not at the first window (%s)" % [id, resolved])

	raised.clear()
	diagnosis = _diagnosis_of(checks, rule, raised, resolved)
	for window in range(1, WINDOWS + 1):
		_feed(diagnosis, window, spike.call(window))
	checks.expect(raised.is_empty(), "%s does not fire on a single window's spike" % id)


func _check_verdict(checks: Checks) -> void:
	var passed := Proofs.verdict(PackedStringArray(["A"]), PackedStringArray(["A"]))
	checks.expect(passed["passed"], "a scene that fired its rule and nothing else passes")
	var missed := Proofs.verdict(PackedStringArray(["A", "B"]), PackedStringArray(["B"]))
	checks.expect(not missed["passed"] and missed["missed"] == PackedStringArray(["A"]) and
			missed["false_fires"].is_empty(), "a scene that did not fire its rule fails, naming it")
	var extra := Proofs.verdict(PackedStringArray(), PackedStringArray(["C", "C"]))
	checks.expect(not extra["passed"] and extra["false_fires"] == PackedStringArray(["C"]) and
			extra["missed"].is_empty(),
			"a clean scene that fired a rule fails, naming the rule once")
	checks.expect_eq(Proofs.rule_ids(true), PackedStringArray(["CPU-NODES-001", "PHYS-JITTER-001", "MEM-LEAK-001",
			"CPU-LOG-001", "CPU-LOG-002"]),
			"the headless proofs are those of the rules that read only counts and settings")
