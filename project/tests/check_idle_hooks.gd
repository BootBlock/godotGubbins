## The figure `log.idle_hooks`: the functions that only print and that run while their switch is off. The regressions
## each check catches: a scan that runs, or keeps a frame signal, while nothing reads the figure; a walk that one frame
## pays whole; a node counted whose switch is on, or that does not process; a switch read the wrong way round; a base
## script's function missed, or counted where the script overrides it; a finding that names the places of the messages
## in place of the functions, or the other way; a script that changed and is still judged by its old source; a node
## that each walk counts again; and a tree with no such function, or no script, read as not measured. Which functions count is pinned natively (tests/native/test_idle_hook.cpp).
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Proofs := preload("res://diagnose/proofs.gd")
const Ticker := preload("res://diagnose/ticker.gd")
const IdleTracer := preload("res://diagnose/idle_tracer.gd")
const Inherits := preload("res://tests/idle_hooks/inherits.gd")
const Overrides := preload("res://tests/idle_hooks/overrides.gd")
const QuietStep := preload("res://tests/idle_hooks/quiet_step.gd")
const FIGURE := "log.idle_hooks"
const TRACER_PLACE := "res://diagnose/idle_tracer.gd:7: _process does nothing while trace is off (nodes: %d)"
const STEP_PLACE := "res://tests/idle_hooks/quiet_step.gd:7: _physics_process does nothing while quiet is on (nodes: 1)"
## Enough nodes that one walk needs several frames.
const MANY := 1500
## How long a finding is waited for, at most.
const WAIT_SECONDS := 10.0
## The frame rate while it runs: the tracer whose switch is on prints a message a frame.
const FRAME_RATE := 60
## Past the start of the next walk (every 5 s) and its end.
const NEXT_WALK_SECONDS := 6.0
const SOURCE := "extends Node\nvar trace := false\nvar turns := 0\nfunc _process(_delta):\n\tif trace:\n\t\tprint(1)\n"


func run(checks: Checks, tree: SceneTree) -> void:
	if OS.get_cmdline_user_args().has("--diagnose-off"):
		return
	var max_fps_before := Engine.max_fps
	Engine.max_fps = FRAME_RATE
	await _check_held_only_while_read(checks, tree)
	await _check_what_counts(checks, tree)
	await _check_changed_source(checks, tree)
	Engine.max_fps = max_fps_before


## Waits until `diagnosis`, held, has raised `count` findings, and answers them by rule id.
static func _raised(tree: SceneTree, diagnosis: GubbinsDiagnosis, count: int) -> Dictionary:
	var raised := {}
	var on_raised := func(finding: GubbinsFinding) -> void: raised[finding.get_rule_id()] = finding
	diagnosis.finding_raised.connect(on_raised)
	var started := Time.get_ticks_msec()
	while raised.size() < count and Time.get_ticks_msec() - started < WAIT_SECONDS * 1000.0:
		await tree.process_frame
	diagnosis.finding_raised.disconnect(on_raised)
	return raised


## The figure as a fresh reader has it, and the places of its finding: [NAN, none] where it was not measured in time.
static func _read(tree: SceneTree) -> Array:
	var diagnosis := Proofs.evidence_diagnosis(FIGURE + " >= 0", PackedStringArray([FIGURE]))
	diagnosis.acquire()
	var raised := await _raised(tree, diagnosis, 1)
	diagnosis.release()
	if raised.is_empty():
		return [NAN, PackedStringArray()]
	var finding: GubbinsFinding = raised.values()[0]
	return [finding.get_evidence()[FIGURE], finding.get_places()]


func _check_held_only_while_read(checks: Checks, tree: SceneTree) -> void:
	checks.expect(GubbinsFigures.has(FIGURE), "the figure is in the catalogue")
	var before := Checks.frame_connections(tree)
	var messages := Proofs.evidence_diagnosis("log.per_second >= 0", PackedStringArray(["log.per_second"]))
	messages.acquire()
	var with_messages := Checks.frame_connections(tree)
	messages.release()
	var hooks := Proofs.evidence_diagnosis(FIGURE + " >= 0", PackedStringArray([FIGURE]))
	checks.expect_eq(Checks.frame_connections(tree), before, "a diagnosis not held looks for no function")
	hooks.acquire()
	var with_hooks := Checks.frame_connections(tree)
	checks.expect_eq(with_hooks[1], with_messages[1] + 1,
			"only a reader of the idle functions follows the frame to look for them")
	hooks.release()
	checks.expect_eq(Checks.frame_connections(tree), before, "the last reader letting go leaves no frame signal")
	await Checks.frames(tree, 2)


func _check_what_counts(checks: Checks, tree: SceneTree) -> void:
	var scene := Node.new()
	var idle: Array[Node] = [IdleTracer.new(), IdleTracer.new(), IdleTracer.new(), Inherits.new(), QuietStep.new()]
	for node in idle:
		scene.add_child(node)
	var printing := IdleTracer.new()
	printing.trace = true
	scene.add_child(printing)
	var disabled := IdleTracer.new()
	disabled.process_mode = Node.PROCESS_MODE_DISABLED
	scene.add_child(disabled)
	scene.add_child(Overrides.new())
	for index in MANY:
		scene.add_child(Ticker.new())
	tree.root.add_child(scene)
	var stopped := IdleTracer.new()
	scene.add_child(stopped)
	stopped.set_process(false)

	var hook_rule := GubbinsRule.new()
	hook_rule.id = "TEST-HOOKS-001"
	hook_rule.trigger = FIGURE + " >= 0"
	hook_rule.evidence = PackedStringArray([FIGURE])
	var message_rule := GubbinsRule.new()
	message_rule.id = "TEST-MESSAGES-001"
	message_rule.trigger = "log.per_second > 0"
	message_rule.evidence = PackedStringArray(["log.per_second"])
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = GubbinsProbes.new()
	diagnosis.rules = [hook_rule, message_rule] as Array[GubbinsRule]
	diagnosis.acquire()
	await tree.process_frame
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect(diagnosis.get_findings().is_empty(), "one frame does not pay for the whole walk")
	var raised := await _raised(tree, diagnosis, 2)
	diagnosis.release()
	checks.expect_eq(raised.size(), 2, "both log figures are measured")
	if raised.size() == 2:
		var hooks: GubbinsFinding = raised["TEST-HOOKS-001"]
		checks.expect_eq(hooks.get_evidence()[FIGURE], float(idle.size()), "each idle function of a node counts once")
		checks.expect_eq(hooks.get_places(), PackedStringArray([TRACER_PLACE % 4, STEP_PLACE]),
				"the finding names the functions, the one on the most nodes first, and no message")
		var message_places: PackedStringArray = raised["TEST-MESSAGES-001"].get_places()
		checks.expect(not message_places.is_empty() and not "\n".join(message_places).contains("does nothing"),
				"a finding on the messages names no idle function (%s)" % message_places)

	for node in idle:
		node.set_process(false)
		node.set_physics_process(false)
	var cleared := await _read(tree)
	checks.expect_eq(cleared, [0.0, PackedStringArray()], "with the calls stopped, the figure is 0")
	scene.free()


## The scan keeps what it read of a script, so a script that changed while it ran must be read again, and one that did
## not change must count no more than in the walk before.
func _check_changed_source(checks: Checks, tree: SceneTree) -> void:
	var script := GDScript.new()
	script.source_code = SOURCE
	script.reload()
	var node := Node.new()
	node.set_script(script)
	tree.root.add_child(node)
	var steady := IdleTracer.new()
	tree.root.add_child(steady)
	var holder := Proofs.evidence_diagnosis(FIGURE + " >= 0", PackedStringArray([FIGURE]))
	holder.acquire()
	checks.expect_eq((await _read(tree))[0], 2.0, "a script made in code counts")
	script.source_code = SOURCE + "\tturns += 1\n"
	script.reload(true)
	await tree.create_timer(NEXT_WALK_SECONDS).timeout
	checks.expect_eq((await _read(tree))[0], 1.0,
			"a script that changed is read again, and one that did not counts once")
	holder.release()
	node.free()
	steady.free()
	checks.expect_eq(await _read(tree), [0.0, PackedStringArray()], "a tree where no script processes has a count of 0")
