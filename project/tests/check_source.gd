## A game's source of rows: declared once, sampled at its rate, and never while hidden.
extends RefCounted

const Checks := preload("res://tests/checks.gd")


class CountingSource extends GubbinsSource:
	var declared := 0
	var sampled := 0

	func _get_rows() -> Array[GubbinsRowSpec]:
		declared += 1
		var row := GubbinsRowSpec.new()
		row.id = &"enemies"
		row.unit = GubbinsRowSpec.UNIT_COUNT
		return [row]

	func _get_rate_hz() -> float:
		return 4.0

	func _sample(now_usec: int) -> PackedFloat64Array:
		sampled += 1
		return PackedFloat64Array([float(now_usec)])


func run(checks: Checks, _tree: SceneTree) -> void:
	var source := CountingSource.new()
	checks.expect(not source.poll(0), "a hidden source is not sampled")
	checks.expect_eq(source.sampled, 0, "a hidden source's _sample is never called")
	source.acquire_shown()
	checks.expect(source.poll(1_000_000), "a shown source is sampled at once")
	checks.expect(not source.poll(1_100_000), "not again before its interval")
	checks.expect(source.poll(1_250_000), "again once its interval (a quarter second) has passed")
	checks.expect_eq(source.get_values(), PackedFloat64Array([1_250_000.0]), "its values are the last sample's")
	source.get_rows()
	checks.expect_eq(source.declared, 1, "its rows are asked once")
	# Two views show it: the first to let go must not hide it under the other.
	source.acquire_shown()
	source.release_shown()
	checks.expect(source.is_shown(), "a source two views hold stays shown when one lets go")
	source.release_shown()
	checks.expect(not source.is_shown(), "the last holder hides it")
	checks.expect(not source.poll(9_000_000), "a source hidden again is not sampled")
	checks.expect_eq(source.sampled, 2, "two samples in all")
