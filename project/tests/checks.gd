## The record of a run of checks: what passed and what failed, each failure named by its group.
extends RefCounted

var failures: PackedStringArray = []
var passed := 0
## What could not be checked here, each with its group and why: no pass and no failure, and the run names it.
var not_run: PackedStringArray = []
## The group running now, which names its failures.
var group := ""
## The steps that `is_mine` counted.
var _steps := 0


## Whether this run takes the next step of a long group. With `--part=2/3`, a run takes the second of each three steps, so
## three runs at the same time share the group. Without it, a run takes every step.
func is_mine() -> bool:
	_steps += 1
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--part="):
			var part := argument.trim_prefix("--part=").split_floats("/")
			if part.size() != 2 or part[0] < 1 or part[0] > part[1]:
				fail("--part=%s is not such as 2/3" % argument.trim_prefix("--part="))
				return true
			return (_steps - 1) % int(part[1]) == int(part[0]) - 1
	return true


## Waits `count` frames of `tree`.
static func frames(tree: SceneTree, count: int) -> void:
	for frame in count:
		await tree.process_frame


## Waits until the engine `process` ends, and answers whether it did within `seconds`. One that did not is stopped: it
## may wait for an answer that nobody gives.
static func child_ended(tree: SceneTree, process: int, seconds: float) -> bool:
	var limit_msec := Time.get_ticks_msec() + int(seconds * 1000.0)
	while OS.is_process_running(process):
		if Time.get_ticks_msec() > limit_msec:
			OS.kill(process)
			return false
		await tree.create_timer(0.05).timeout
	return true


## Waits for the first reading of the machine's memory. Fails a check and answers false where none arrives in 5 s.
static func memory_read(checks: RefCounted, tree: SceneTree) -> bool:
	var limit_msec := Time.get_ticks_msec() + 5_000
	while GubbinsMachineMemory.physical_bytes() == GubbinsMachineMemory.UNKNOWN:
		if Time.get_ticks_msec() > limit_msec:
			checks.fail("no reading of the machine's memory arrived within 5 s")
			return false
		await tree.process_frame
	return true


## Whether this system has a count of the heaps' bytes (`GubbinsCounters.heap_bytes_now`): Windows from build 20348.
static func system_counts_heaps() -> bool:
	return OS.get_name() == "Windows" and OS.get_version().get_slice(".", 2).to_int() >= 20348


## How many callables are connected to each frame signal: the tree's physics and process frames and the rendering
## server's frame pre-draw and post-draw, so a check can prove that a stopped probe or a hidden board left none behind.
static func frame_connections(tree: SceneTree) -> Array[int]:
	return [tree.physics_frame.get_connections().size(), tree.process_frame.get_connections().size(),
			RenderingServer.frame_pre_draw.get_connections().size(),
			RenderingServer.frame_post_draw.get_connections().size()]


## `count` as the suite writes a count: whole, with thousands separators ("1,200").
static func count_text(count: int) -> String:
	var digits := str(absi(count))
	var out := ""
	while digits.length() > 3:
		out = "," + digits.right(3) + out
		digits = digits.left(digits.length() - 3)
	return ("-" if count < 0 else "") + digits + out


func fail(message: String) -> void:
	failures.append("%s: %s" % [group, message] if not group.is_empty() else message)


## Records that `what` was not checked, and why.
func leave_out(what: String, why: String) -> void:
	not_run.append("%s: %s (%s)" % [group, what, why])


func expect(condition: bool, message: String) -> void:
	if condition:
		passed += 1
	else:
		fail(message)


func expect_eq(actual: Variant, expected: Variant, message: String) -> void:
	expect(actual == expected, "%s (got %s, expected %s)" % [message, actual, expected])


func expect_near(actual: float, expected: float, tolerance: float, message: String) -> void:
	expect(absf(actual - expected) <= tolerance, "%s (got %s, expected %s within %s)" % [message, actual, expected,
			tolerance])
