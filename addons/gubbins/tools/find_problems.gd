## Plays a scene, lets the rules judge it, and prints what they found, the costliest first.
##
## godot --headless --path <project> --script res://addons/gubbins/tools/find_problems.gd -- <scene> <seconds> [--prompt]
##
## With --prompt it prints the whole task for each finding: what was measured, the likely causes, the fixes and how to verify one.
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var arguments := OS.get_cmdline_user_args()
	if arguments.size() < 2 or not arguments[1].is_valid_float():
		printerr("find_problems: give the scene and the seconds, such as: -- res://main.tscn 10")
		quit(1)
		return
	if change_scene_to_file(arguments[0]) != OK:
		quit(1)
		return
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.acquire()
	for problem in diagnosis.get_problems():
		print("Problem with a rule: ", problem)
	await create_timer(float(arguments[1])).timeout
	print("Findings: ", diagnosis.get_findings().size())
	for finding: GubbinsFinding in diagnosis.get_findings():
		if arguments.has("--prompt"):
			print(GubbinsPromptBuilder.new().build(GubbinsEvidence.gather(finding)).get_text())
			continue
		# What limits the frame says nothing of a finding that takes no time.
		var has_cost := not finding.get_rule().costs_no_frame_time()
		print(finding.get_rule_id(), ", bound by: " + finding.get_verdict() if has_cost else "")
		print("  cost: ", "not measured" if is_nan(finding.get_cost_ms()) else "%.2f ms a frame" % finding.get_cost_ms() if has_cost else "none in the time of a frame. It takes memory"
				if finding.get_rule().area == &"memory" else "none in the time of a frame")
		var evidence := finding.get_evidence()
		for figure: String in evidence:
			print("  evidence: ", figure, " = ", GubbinsFigures.write_value(figure, evidence[figure]))
		var guidebook := GubbinsGuidebook.get_shared() # Null while its module is off.
		var guidance: GubbinsGuidance = guidebook.get_guidance(finding.get_rule().guidance_id) if guidebook != null else null
		if guidance != null: # A rule of the game itself may have none.
			for check in guidance.first_checks:
				print("  check: ", check)
	diagnosis.release()
	quit()
