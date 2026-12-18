## The windowed proof of the core rule pack: runs each proof scene (proofs.gd) for its fixed time with a live diagnosis
## of the core pack, then the clean scene, and prints which rules each one fired. Exit code 0 when every scene fired
## its rules and nothing else and the clean scene fired none; 1 on a miss, a false fire, or a pack that did not load.
##
## It is a timing run (its rules read the frame's times and the GPU's), so it runs windowed on a real GPU, one process
## at a time, as part of a release's measurement block, never on a shared CI runner:
##     godot --path project --script res://diagnose/run_proofs.gd [-- --only=<scene file name>]
## The host's budgets are the proof budgets (proofs.gd, PROOF_BUDGETS), so the modest scenes cross them on any desktop.
extends SceneTree

const Proofs := preload("res://diagnose/proofs.gd")
const EXTENSION_PATH := "res://addons/gubbins/gubbins.gdextension"
## The window every scene draws in, so the pixel-bound proofs cost the same on every run.
const WINDOW_SIZE := Vector2i(1280, 720)
## Frames given to a scene to leave the tree before the next one starts.
const SETTLE_FRAMES := 5


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var only := ""
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=")
	if not GDExtensionManager.is_extension_loaded(EXTENSION_PATH) or not GubbinsModules.is_active("diagnose"):
		printerr("run_proofs: the library is not loaded, or Diagnose is switched off.")
		quit(1)
		return
	var host := GubbinsHost.new()
	host.budgets = load(Proofs.PROOF_BUDGETS)
	GubbinsHost.install(host)
	root.size = WINDOW_SIZE

	var probe := GubbinsDiagnosis.new()
	var loaded := probe.get_rule_ids()
	var pack_loaded := probe.get_problems().is_empty()
	for problem in probe.get_problems():
		printerr("run_proofs: ", problem)
	for id in Proofs.rule_ids(false):
		if not loaded.has(id):
			printerr("run_proofs: the rule %s is not loaded here (skipped: %s)." % [id, probe.get_skipped_ids()])
			pack_loaded = false
	if not pack_loaded:
		quit(1)
		return

	var runs: Array[Dictionary] = []
	runs.append_array(Proofs.PROOFS)
	runs.append({"scene": Proofs.CLEAN, "fires": [], "seconds": Proofs.CLEAN_SECONDS})
	var failed := 0
	for proof: Dictionary in runs:
		var scene_path: String = proof["scene"]
		if not only.is_empty() and scene_path.get_file().get_basename() != only:
			continue
		var fired := await _fired_in(scene_path, proof["seconds"])
		var verdict := Proofs.verdict(PackedStringArray(proof["fires"]), fired)
		print("%s: fired %s; %s" % [scene_path.get_file().get_basename(), fired,
				"PASS" if verdict["passed"] else "FAIL (missed %s, false fires %s)" % [verdict["missed"],
						verdict["false_fires"]]])
		failed += 0 if verdict["passed"] else 1
	print("%d scene(s) failed." % failed if failed > 0 else "Every scene passed.")
	quit(1 if failed > 0 else 0)


## Runs the scene at `scene_path` for `seconds` under a diagnosis of its own, and answers the rules it raised, in order.
func _fired_in(scene_path: String, seconds: float) -> PackedStringArray:
	var scene: Node = load(scene_path).instantiate()
	root.add_child(scene)
	var fired := PackedStringArray()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
		if not fired.has(finding.get_rule_id()):
			fired.append(finding.get_rule_id()))
	diagnosis.acquire()
	var started := Time.get_ticks_usec()
	while Time.get_ticks_usec() - started < seconds * 1_000_000.0:
		await process_frame
	diagnosis.release()
	scene.queue_free()
	for frame in SETTLE_FRAMES:
		await process_frame
	return fired
