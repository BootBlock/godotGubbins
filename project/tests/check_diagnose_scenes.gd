## The core rule pack on real scenes, headless: each proof scene whose rule reads only counts and settings
## (diagnose/proofs.gd) runs in the tree under a live diagnosis of those rules, which must fire its rule and no other;
## then the clean scene, which must fire none. Each runs for the proof horizon (proofs.gd, HORIZON_WINDOWS), past the
## last window at which any core rule can first be raised, so "no other" covers the slowest of them (the leak rule) on
## every scene. Counts by the clock, not times, so the checks are deterministic, on a busy machine too. The regressions
## they catch: a count or setting rule that a real cause does not fire, or that a clean scene or another rule's scene
## fires; a census, a monitor or a setting the live figures read wrongly; and a scene that no longer causes its rule.
## The rules that read times and the GPU are proven windowed, by diagnose/run_proofs.gd.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Proofs := preload("res://diagnose/proofs.gd")
const CORE_PACK := "res://addons/gubbins/rules/core"
## The frame rate the scenes run at, so the checks spare the machine; a scene that sets its own (physics jitter) keeps
## its own.
const FRAME_RATE := 60


func run(checks: Checks, tree: SceneTree) -> void:
	if OS.get_cmdline_user_args().has("--diagnose-off"):
		return
	var rules := _headless_rules()
	checks.expect_eq(rules.size(), Proofs.rule_ids(true).size(), "the headless proofs' rules are in the core pack")
	var host_before := GubbinsHost.get_installed()
	GubbinsHost.install(GubbinsHost.new())
	var max_fps_before := Engine.max_fps
	Engine.max_fps = FRAME_RATE
	for proof: Dictionary in Proofs.PROOFS:
		if not proof["headless"] or not checks.is_mine():
			continue
		var fired := await _fired_in(checks, tree, proof["scene"], rules)
		var verdict := Proofs.verdict(PackedStringArray(proof["fires"]), fired)
		checks.expect(verdict["passed"], "%s fires %s and nothing else (fired %s)" % [proof["scene"].get_file(),
				proof["fires"], fired])
	if checks.is_mine():
		var clean := await _fired_in(checks, tree, Proofs.CLEAN, rules)
		checks.expect(clean.is_empty(), "the clean scene fires no rule (fired %s)" % clean)
	Engine.max_fps = max_fps_before
	if checks.is_mine():
		_check_growth(checks, tree)
	if checks.is_mine():
		await _check_pressure(checks, tree)
	GubbinsHost.install(host_before)


## The rule that takes a minute and a half, on the memory that the engine counts, with a second of the diagnosis for each
## step: a history that only grows fires it and not the leak rule, and one that stops as a full cache does is silent.
static func _check_growth(checks: Checks, tree: SceneTree) -> void:
	var rules := _rules_of(PackedStringArray(["MEM-LEAK-001", "MEM-GROWTH-001"]))
	for full_at: int in [Proofs.GROWTH_WINDOWS, 40]:
		var scene: Node = load(Proofs.GROWTH).instantiate()
		tree.root.add_child(scene)
		var fired := PackedStringArray()
		var diagnosis := GubbinsDiagnosis.new()
		diagnosis.probes = GubbinsProbes.new()
		diagnosis.rules = rules
		diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: fired.append(finding.get_rule_id()))
		for window in range(1, Proofs.GROWTH_WINDOWS + 1):
			if window <= full_at:
				for entry in int(scene.PER_SECOND):
					scene.remember()
			diagnosis.evaluate(window * 1_000_000)
		checks.expect_eq(fired, PackedStringArray(["MEM-GROWTH-001"] if full_at > 40 else []),
				"what a history that grows for %d seconds fires" % full_at)
		scene.free()


## The rule on the machine's own memory, with a second of the diagnosis for each step: silent on this machine with its
## own budget, and raised where the budget is above all the machine has.
static func _check_pressure(checks: Checks, tree: SceneTree) -> void:
	if not await Checks.memory_read(checks, tree):
		return
	for path: String in [Proofs.CLEAN, Proofs.PRESSURE]:
		var scene: Node = load(path).instantiate()
		tree.root.add_child(scene)
		var raised := PackedInt32Array()
		var diagnosis := GubbinsDiagnosis.new()
		diagnosis.probes = GubbinsProbes.new()
		diagnosis.rules = _rules_of(PackedStringArray(["MEM-PRESSURE-001"]))
		diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
			raised.append(finding.get_raised_usec() / 1_000_000))
		for window in range(1, 11):
			diagnosis.evaluate(window * 1_000_000)
		checks.expect_eq(raised, PackedInt32Array([5] if path == Proofs.PRESSURE else []),
				"when %s raises the rule" % path.get_file())
		scene.free()


## The core pack's rules that the headless proofs fire.
static func _headless_rules() -> Array[GubbinsRule]:
	return _rules_of(Proofs.rule_ids(true))


static func _rules_of(ids: PackedStringArray) -> Array[GubbinsRule]:
	var rules: Array[GubbinsRule] = []
	var files := ResourceLoader.list_directory(CORE_PACK)
	files.sort()
	for file in files:
		var rule := load(CORE_PACK.path_join(file)) as GubbinsRule
		if rule != null and ids.has(rule.id):
			rules.append(rule)
	return rules


## Runs the scene at `scene_path` under a held diagnosis of `rules` for the proof horizon, and answers the rules it
## fired, in order.
static func _fired_in(checks: Checks, tree: SceneTree, scene_path: String,
		rules: Array[GubbinsRule]) -> PackedStringArray:
	var scene: Node = load(scene_path).instantiate()
	tree.root.add_child(scene)
	var fired := PackedStringArray()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = GubbinsProbes.new()
	diagnosis.rules = rules
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
		if not fired.has(finding.get_rule_id()):
			fired.append(finding.get_rule_id()))
	diagnosis.acquire()
	checks.expect(await Proofs.watch(tree, diagnosis), "%s runs for the whole horizon" % scene_path.get_file())
	diagnosis.release()
	scene.free()
	await Checks.frames(tree, 2)
	return fired
