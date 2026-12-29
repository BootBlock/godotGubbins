# Find the problems of a scene

This script runs a scene, lets the rules judge it, and prints what they found. Save it in the project, and delete it when you
are done:

```gdscript res://find_problems.gd
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var arguments := OS.get_cmdline_user_args()
	change_scene_to_file(arguments[0])
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.acquire()
	await create_timer(float(arguments[1])).timeout
	print("Findings: ", diagnosis.get_findings().size())
	for finding: GubbinsFinding in diagnosis.get_findings():
		if arguments.has("--prompt"):
			print(GubbinsPromptBuilder.new().build(GubbinsEvidence.gather(finding)).get_text())
			continue
		print(finding.get_rule_id(), ", bound by: ", finding.get_verdict())
		print("  cost: %.2f ms a frame" % finding.get_cost_ms())
		print("  evidence: ", finding.get_evidence())
		var guidance: GubbinsGuidance = GubbinsGuidebook.get_shared().get_guidance(finding.get_rule().guidance_id)
		if guidance != null: # A rule of the game itself may have none.
			for check in guidance.first_checks:
				print("  check: ", check)
	diagnosis.release()
	quit()
```

Give it the scene and the seconds to watch. Most rules need a condition to hold for some seconds, so give 10 or
more. For memory that grows, give 40:

```console
$ godot --headless --path . --script res://find_problems.gd -- res://diagnose/nodes_processing.tscn 8
Findings: 1
CPU-NODES-001, bound by: Waiting: work 0.4 of 6.9 ms
  cost: 0.10 ms a frame
  evidence: { "nodes_processing": 1100.0, "nodes_physics_processing": 0.0, "budget.nodes_processing": 1000.0, "process.mean": 0.3674 }
  check: Find the scripts with _process or _physics_process that are instanced most often (the Remote scene tree while the game runs shows the instances).
  check: For each, ask whether it needs to run every frame, or only on an event, a timer or while visible.
  check: Check the Profiler for script functions called thousands of times a frame.
```

If the game must reach a state first, change the scene and wait for that state before `acquire`.

## Read the answer

- **bound by** says what limits the frame. `Held by` means that the frame rate is at a limit that somebody set, so a finding is a
  risk and not the cause of a low frame rate. `Waiting` means that most of the frame went outside the work of the game. With a short
  frame, as here, the game has time to spare. With a long one, look for something that holds the main thread.
- **cost** is what the rule takes the problem to cost, in milliseconds a frame, and the costliest finding comes first. For some rules
  it is an estimate: CPU-NODES-001 takes 0.001 ms for each node over the limit. 0 or NaN means that no time is known.
- **evidence** has the figures that the rule read. `budget.` is the limit. NaN means that it is not measured.
- **No findings:** the scene is within its budgets, or the time was too short, or the fault is one that a run without a window
  cannot show. The rules GPU-FILL-001, GPU-GI-001, GPU-SHADOW-001, GPU-COMPILE-001 and CPU-DRAWCALLS-001 need a window.

## Act on a finding

Run the script with `--prompt` at the end. For each finding you get the whole task: what was measured, the likely causes, the
fixes with their trade-offs, how to verify the fix, and Godot's own pages about it. Follow it from the top.

1. Work through the first checks in the project's code. Name the cause that you can show.
2. [Save a baseline](prove.md) of the scene.
3. Make the fix.
4. Run the script again for the same time. The finding must be gone. Then compare with the baseline.

If the user gave you such a prompt, you have the first step already.

## Which rewrite does a script need?

The advisor reads the script that a cost scope times, and says what to change: less work, a better script, C++, threads or a
shader. It works in the findings view, for a finding about the processor or physics: [show](show.md) it to the user, who can press
**Copy rewrite prompt** for you. Put [cost scopes](record.md) around the suspects first. Without a scope it has nothing to read.
