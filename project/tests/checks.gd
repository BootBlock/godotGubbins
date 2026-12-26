## The record of a run of checks: what passed and what failed, each failure named by its group.
extends RefCounted

var failures: PackedStringArray = []
var passed := 0
## What could not be checked here, each with its group and why: no pass and no failure, and the run names it.
var not_run: PackedStringArray = []
## The group running now, which names its failures.
var group := ""


## Waits `count` frames of `tree`.
static func frames(tree: SceneTree, count: int) -> void:
	for frame in count:
		await tree.process_frame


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
