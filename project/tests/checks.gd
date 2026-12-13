## The record of a run of checks: what passed and what failed, each failure named by its group.
extends RefCounted

var failures: PackedStringArray = []
var passed := 0
## The group running now, which names its failures.
var group := ""


func fail(message: String) -> void:
	failures.append("%s: %s" % [group, message] if not group.is_empty() else message)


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
