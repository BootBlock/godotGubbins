## What the log figures cost: a printed message with the count of messages never held, held and let go, and a frame of
## the walk that looks for idle log functions. Not a check: it prints times, for the maintainer of docs/diagnose.md.
##
## Run it on a quiet machine, with a release build of the library:
##     godot --headless --path project --script res://diagnose/measure_log_figures.gd > messages.txt
## The messages it times go to the standard output and the results to the standard error. It takes under a minute.
extends SceneTree

const Proofs := preload("res://diagnose/proofs.gd")
const Ticker := preload("res://diagnose/ticker.gd")
const IdleTracer := preload("res://diagnose/idle_tracer.gd")
## Messages timed in one go, and how often each condition is timed. The median of the rounds is reported.
const MESSAGES := 500
const MESSAGE_ROUNDS := 9
## The tree: nodes that do not process, nodes that process a function that does work, and idle tracers.
const STILL_NODES := 8000
const TICKING_NODES := 1500
const IDLE_NODES := 500
const WALK_ROUNDS := 30
## A walk visits this many nodes a frame.
const NODES_PER_FRAME := 512
const SETTLE_FRAMES := 10


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	if not GubbinsModules.is_enabled("diagnose"):
		printerr("measure_log_figures: the library is not loaded, or Diagnose is switched off.")
		quit(1)
		return
	await _measure_messages()
	await _measure_walk()
	quit(0)


static func _median(values: Array[float]) -> float:
	values.sort()
	return values[values.size() >> 1]


## The microseconds a message takes, the mean of one round.
static func _message_usec() -> float:
	var started := Time.get_ticks_usec()
	for index in MESSAGES:
		print("measure_log_figures: message ", index)
	return float(Time.get_ticks_usec() - started) / MESSAGES


func _measure_messages() -> void:
	var never: Array[float] = []
	for round_index in MESSAGE_ROUNDS:
		never.append(_message_usec())
		await process_frame
	var held: Array[float] = []
	var let_go: Array[float] = []
	var diagnosis := Proofs.evidence_diagnosis("log.per_second >= 0", PackedStringArray(["log.per_second"]))
	# In turn, so a drift of the machine's load falls on both.
	for round_index in MESSAGE_ROUNDS:
		diagnosis.acquire()
		held.append(_message_usec())
		diagnosis.release()
		let_go.append(_message_usec())
		await process_frame
	printerr("A message: %.2f us before the first hold, %.2f us held, %.2f us let go." % [_median(never), _median(held),
			_median(let_go)])


## The mean microseconds of the next `frames` frames with a diagnosis of `figure` just held.
func _frame_usec(figure: String, frames: int) -> float:
	var diagnosis := Proofs.evidence_diagnosis(figure + " >= 0", PackedStringArray([figure]))
	for index in SETTLE_FRAMES:
		await process_frame
	diagnosis.acquire()
	var started := Time.get_ticks_usec()
	for index in frames:
		await process_frame
	var spent := Time.get_ticks_usec() - started
	diagnosis.release()
	return float(spent) / frames


func _measure_walk() -> void:
	var scene := Node.new()
	for index in STILL_NODES:
		scene.add_child(Node.new())
	for index in TICKING_NODES:
		scene.add_child(Ticker.new())
	for index in IDLE_NODES:
		scene.add_child(IdleTracer.new())
	root.add_child(scene)
	Engine.max_fps = 0
	# An engine with no window sleeps this long each frame, which would hide the walk.
	OS.low_processor_usage_mode_sleep_usec = 1
	var frames := floori(float(scene.get_child_count()) / NODES_PER_FRAME)
	var without: Array[float] = []
	var walking: Array[float] = []
	for round_index in WALK_ROUNDS:
		# Both hold the sampler and evaluate one rule, so the walk is the only difference.
		without.append(await _frame_usec("process.last", frames))
		walking.append(await _frame_usec("log.idle_hooks", frames))
	var plain := _median(without)
	var with_walk := _median(walking)
	printerr("A frame over %d nodes: %.1f us, and %.1f us while a walk runs: %.1f us a frame, %d frames a walk." % [
			scene.get_child_count(), plain, with_walk, with_walk - plain, frames])
	scene.free()
