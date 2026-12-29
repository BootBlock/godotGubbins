## The windowed proof of the core rule pack: runs each proof scene (proofs.gd) for the proof horizon (proofs.gd,
## HORIZON_WINDOWS, past the last window at which any core rule but MEM-GROWTH-001 can first be raised, or the `windows` of a scene) with a live diagnosis of the core
## pack, then the clean scene for as long, and prints which rules each one fired; then, on the shadows scene, checks
## that each render info figure reads its own pass of the main view (headless every pass reads 0, so only a run that
## draws can tell the passes apart). Exit code 0 when every scene fired its rules and nothing else, the clean scene
## fired none and every render info figure read its pass; 1 on a miss, a false fire, a figure read from another pass,
## or a pack that did not load.
##
## It is a timing run (its rules read the frame's times and the GPU's), so it runs windowed on a real GPU, one process
## at a time, as part of a release's measurement block, never on a shared CI runner:
##     godot --path project --script res://diagnose/run_proofs.gd [-- --only=<scene file name>]
## The host's budgets are the proof budgets (proofs.gd, PROOF_BUDGETS), so the modest scenes cross them on any desktop.
extends SceneTree

const Proofs := preload("res://diagnose/proofs.gd")
const BrokenChecks := preload("res://tests/broken_checks.gd")
const EXTENSION_PATH := "res://addons/gubbins/gubbins.gdextension"
## The window every scene draws in, so the pixel-bound proofs cost the same on every run.
const WINDOW_SIZE := Vector2i(1280, 720)
## Frames given to a scene to leave the tree before the next one starts.
const SETTLE_FRAMES := 5
## Frames the shadows scene draws before its render passes are read, so its shadow maps are drawn.
const PASS_FRAMES := 30


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var only := ""
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=")
	if not GDExtensionManager.is_extension_loaded(EXTENSION_PATH) or not GubbinsModules.is_enabled("diagnose"):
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
	runs.append({"scene": Proofs.CLEAN, "fires": [], "windows": Proofs.GROWTH_WINDOWS})
	if not only.is_empty():
		var names := runs.map(func(proof: Dictionary) -> String: return proof["scene"].get_file().get_basename())
		if not names.has(only):
			printerr("run_proofs: there is no scene %s. The scenes are %s." % [only, ", ".join(names)])
			quit(1)
			return
	var failed := 0
	var broken := BrokenChecks.new()
	OS.add_logger(broken)
	for proof: Dictionary in runs:
		var scene_path: String = proof["scene"]
		if not only.is_empty() and scene_path.get_file().get_basename() != only:
			continue
		var fired := await _fired_in(scene_path, proof.get("windows", Proofs.HORIZON_WINDOWS))
		var verdict := Proofs.verdict(PackedStringArray(proof["fires"]), fired)
		print("%s: fired %s; %s" % [scene_path.get_file().get_basename(), fired,
				"PASS" if verdict["passed"] else "FAIL (missed %s, false fires %s)" % [verdict["missed"],
						verdict["false_fires"]]])
		failed += 0 if verdict["passed"] else 1
	if only.is_empty() and not await _render_passes_read():
		failed += 1
	OS.remove_logger(broken)
	for fault in broken.take():
		printerr("run_proofs: ", fault)
		failed += 1
	if failed > 0:
		print("%d check(s) failed." % failed)
	elif only.is_empty():
		print("Every scene passed, and every render pass was read.")
	else:
		print("%s passed. The other scenes and the render passes were not checked." % only)
	quit(1 if failed > 0 else 0)


## Whether each render info figure reads its own pass of the main view: on the shadows scene, whose visible and shadow
## passes both draw and differ, each figure must equal the engine's reading of its pass in the same frame.
func _render_passes_read() -> bool:
	var scene: Node = load(Proofs.SHADOWS).instantiate()
	root.add_child(scene)
	for frame in PASS_FRAMES:
		await process_frame
	var figures := Proofs.figures_now(PackedStringArray(Proofs.RENDER_PASSES.keys()))
	var viewport := root.get_viewport_rid()
	var passed := true
	for id: String in Proofs.RENDER_PASSES:
		var pass_of: Array = Proofs.RENDER_PASSES[id]
		var engine := float(RenderingServer.viewport_get_render_info(viewport, pass_of[0], pass_of[1]))
		var read: float = figures.get(id, NAN)
		print("render pass %s: figure %s, engine %s" % [id, read, engine])
		passed = passed and read == engine
	var apart: bool = figures.get("visible_draw_calls", 0.0) > 0.0 and figures.get("shadow_draw_calls", 0.0) > 0.0 \
			and figures.get("visible_draw_calls") != figures.get("shadow_draw_calls")
	print("render passes: %s" % ("PASS" if passed and apart else
			"FAIL (a figure read another pass, or the passes did not draw apart)"))
	scene.queue_free()
	for frame in SETTLE_FRAMES:
		await process_frame
	return passed and apart


## Runs the scene at `scene_path` for the proof horizon under a diagnosis of its own, and answers the rules it raised, in
## order.
func _fired_in(scene_path: String, windows: int) -> PackedStringArray:
	var scene: Node = load(scene_path).instantiate()
	root.add_child(scene)
	var fired := PackedStringArray()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
		if not fired.has(finding.get_rule_id()):
			fired.append(finding.get_rule_id()))
	diagnosis.acquire()
	if not await Proofs.watch(self, diagnosis, windows):
		# No rule's id, so the scene fails, the clean one too.
		fired.append("(the horizon was not reached)")
	diagnosis.release()
	scene.queue_free()
	for frame in SETTLE_FRAMES:
		await process_frame
	return fired
