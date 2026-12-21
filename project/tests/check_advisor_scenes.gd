## The advisor on the sample project's advisor scenes, headless: each scene runs under a live diagnosis that reads its
## cost scope, and its calls, elements, unseen and unchanged shares are measured. Its time and what depends on it (its
## share of the process step, its scaling) are fed fixed, so that no assertion rests on how fast a machine is. The
## advice, with the marks of the scene's own script, must name the target and the steps that the scene is there to show.
## The regressions it catches: a scene that no longer shows its kind of hot path; a scope figure measured wrongly on a
## real scene; and a core rule that gives a real hot path the wrong change.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const FRAME_RATE := 60
## The figures measured, by the suffix that names each after its scope.
const MEASURED := {"hot.calls": ".calls", "hot.unseen": ".unseen", "hot.unchanged": ".unchanged",
		"hot.elements": ".elements"}
const FED := {"hot.ms": 6.0, "hot.share_of_process": 80.0, "hot.scaling": 1.0, "budget.process_ms": 4.0}
## How long a scene runs before its figures are read: about 120 frames at the frame rate held.
const SUSTAIN := "2s"
## The most time a scene is given to be measured: a span to watch, not a timing.
const WAIT_USEC := 60_000_000


## Each scene with its scope, the target its advice must name and the steps it must give, in order.
static func _cases() -> Array[Dictionary]:
	return [
		{"scene": "do_less_work", "scope": "props.turn", "target": GubbinsRewriteRule.TARGET_DO_LESS_WORK,
			"steps": ["visibility", "evaluate_when_drawn", "cache"]},
		{"scene": "script_fix", "scope": "units.nearest", "target": GubbinsRewriteRule.TARGET_SCRIPT_FIX,
			"steps": ["algorithm", "caching", "typing"]},
		{"scene": "gpu_compute", "scope": "particles.step", "target": GubbinsRewriteRule.TARGET_GPU_COMPUTE, "steps": []},
		{"scene": "gpu_vertex", "scope": "grass.sway", "target": GubbinsRewriteRule.TARGET_GPU_VERTEX,
			"steps": ["evaluate_when_drawn"]},
		{"scene": "gpu_fragment", "scope": "picture.ripple", "target": GubbinsRewriteRule.TARGET_GPU_FRAGMENT,
			"steps": ["evaluate_when_drawn"]},
		{"scene": "native_cpp", "scope": "foragers.live", "target": GubbinsRewriteRule.TARGET_NATIVE_CPP, "steps": []},
		{"scene": "engine_bound", "scope": "bodies.sync", "target": GubbinsAdvice.NO_TARGET, "steps": []},
	]


func run(checks: Checks, tree: SceneTree) -> void:
	if not GubbinsModules.is_enabled("advisor") or not GubbinsModules.is_enabled("capture"):
		return
	var advisor := GubbinsAdvisor.new()
	# A headless run draws with no renderer.
	advisor.renderer = "forward_plus"
	var max_fps_before := Engine.max_fps
	Engine.max_fps = FRAME_RATE
	for case: Dictionary in _cases():
		var path := "res://advisor/%s/%s" % [case["scene"], case["scene"]]
		var figures := await _measured(tree, path + ".tscn", case["scope"])
		checks.expect(not figures.is_empty(), "%s: its scope is measured" % case["scene"])
		if figures.is_empty():
			continue
		figures.merge(FED)
		var advice := advisor.advise_figures(case["scope"], figures, load(path + ".gd"))
		checks.expect_eq(advice.get_target(), case["target"], "%s: the advice is for its kind of hot path (%s; %s)" %
				[case["scene"], advice.get_recommended(), figures])
		checks.expect_eq(advice.get_step_names(), PackedStringArray(case["steps"]), "%s: the steps to take first (%s)" %
				[case["scene"], figures])
		var worth := advice.get_strength() != GubbinsAdvice.STRENGTH_NOT_WORTH_IT
		checks.expect_eq(worth, case["target"] != GubbinsAdvice.NO_TARGET, "%s: how strongly (%s)" %
				[case["scene"], advice.get_strength_text()])
	Engine.max_fps = max_fps_before


## The figures of `scope` measured while the scene at `scene_path` runs, by metric id; empty where it never ran.
static func _measured(tree: SceneTree, scene_path: String, scope: String) -> Dictionary:
	var ids := PackedStringArray()
	for suffix: String in MEASURED.values():
		ids.append("scope." + scope + suffix)
	var rule := GubbinsRule.new()
	rule.id = "TEST-SCENE-001"
	rule.title = &"TEST-SCENE-001"
	rule.trigger = "scope.%s.calls > 0 for %s" % [scope, SUSTAIN]
	rule.evidence = ids
	var rules: Array[GubbinsRule] = [rule]
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = GubbinsProbes.new()
	diagnosis.rules = rules
	var scene: Node = load(scene_path).instantiate()
	tree.root.add_child(scene)
	diagnosis.acquire()
	var started := Time.get_ticks_usec()
	while diagnosis.get_findings().is_empty() and Time.get_ticks_usec() - started < WAIT_USEC:
		await tree.process_frame
	var figures := {}
	if not diagnosis.get_findings().is_empty():
		var evidence: Dictionary = diagnosis.get_findings()[0].get_evidence()
		for id: String in MEASURED:
			figures[id] = evidence["scope." + scope + MEASURED[id]]
	diagnosis.release()
	tree.root.remove_child(scene)
	scene.free()
	await Checks.frames(tree, 2)
	return figures
