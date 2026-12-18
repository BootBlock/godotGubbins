## The core rule pack on real scenes, headless: each proof scene whose rule reads only counts and settings
## (diagnose/proofs.gd) runs in the tree under a live diagnosis of those rules, which must fire its rule and no other;
## then the clean scene runs as long as the slowest of them, and must fire none. Counts, not times, so the checks are
## deterministic. The regressions they catch: a count or setting rule that a real cause does not fire, or that a clean
## scene fires; a census, a monitor or a setting the live figures read wrongly; and a scene that no longer causes its
## rule. The rules that read times and the GPU are proven windowed, by diagnose/run_proofs.gd.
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
		if not proof["headless"]:
			continue
		var fired := await _fired_in(tree, proof["scene"], rules, proof["seconds"], PackedStringArray(proof["fires"]))
		var verdict := Proofs.verdict(PackedStringArray(proof["fires"]), fired)
		checks.expect(verdict["passed"], "%s fires %s and nothing else (fired %s)" % [proof["scene"].get_file(),
				proof["fires"], fired])
	var clean := await _fired_in(tree, Proofs.CLEAN, rules, Proofs.CLEAN_SECONDS, PackedStringArray())
	checks.expect(clean.is_empty(), "the clean scene fires no rule (fired %s)" % clean)
	Engine.max_fps = max_fps_before
	GubbinsHost.install(host_before)


## The core pack's rules that the headless proofs fire.
static func _headless_rules() -> Array[GubbinsRule]:
	var ids := Proofs.rule_ids(true)
	var rules: Array[GubbinsRule] = []
	var files := ResourceLoader.list_directory(CORE_PACK)
	files.sort()
	for file in files:
		var rule := load(CORE_PACK.path_join(file)) as GubbinsRule
		if rule != null and ids.has(rule.id):
			rules.append(rule)
	return rules


## Runs the scene at `scene_path` under a held diagnosis of `rules` until it has fired every rule of `fires` or
## `seconds` have passed, and answers the rules it fired, in order.
static func _fired_in(tree: SceneTree, scene_path: String, rules: Array[GubbinsRule], seconds: float,
		fires: PackedStringArray) -> PackedStringArray:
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
	var started := Time.get_ticks_usec()
	while Time.get_ticks_usec() - started < seconds * 1_000_000.0:
		await tree.process_frame
		if not fires.is_empty() and Array(fires).all(func(id: String) -> bool: return fired.has(id)):
			break
	diagnosis.release()
	scene.free()
	await Checks.frames(tree, 2)
	return fired
