## GubbinsRunStats through the engine's binding: the rank rule, the sums, a run read as it is now, and the one-line
## report. The native tests pin the logic; these pin what a script sees of it.
extends RefCounted

const Checks := preload("res://tests/checks.gd")


func run(checks: Checks, _tree: SceneTree) -> void:
	var stats := GubbinsRunStats.new()
	for ms in range(200, 0, -1):
		stats.add(float(ms))
	checks.expect_eq(stats.percentile(0.99), 199.0, "the 99th of 200 frames is the second longest")
	checks.expect_eq(stats.median(), 101.0, "the median of 200 is the 101st shortest")
	checks.expect_eq(stats.percentile(0.0), 1.0, "the 0th is the shortest")
	checks.expect_eq(stats.percentile(1.0), 200.0, "the 100th is the longest")
	checks.expect_eq(stats.get_times().size(), 200, "every frame is kept in the order it came")
	checks.expect_eq(stats.get_times()[0], 200.0, "the first frame is first")

	var few := GubbinsRunStats.new()
	for ms in [4.0, 6.0, 20.0]:
		few.add(ms)
	checks.expect_eq(few.count(), 3, "three frames")
	checks.expect_near(few.mean(), 10.0, 0.0001, "the mean of 4, 6 and 20")
	checks.expect_eq(few.best(), 4.0, "the best")
	checks.expect_eq(few.describe(), "3 frames, mean 10.00 ms, median 6.00, 99th 20.00, worst 20.00",
			"the one-line report")
	few.add(30.0)
	checks.expect_eq(few.worst(), 30.0, "a frame added after a figure was read counts")
	few.clear()
	checks.expect_eq(few.worst(), 0.0, "a cleared run reads 0")
	checks.expect_eq(GubbinsRunStats.percentile_of(PackedFloat32Array([1.0, 2.0, 3.0]), 0.99), 3.0,
			"percentile_of takes the same rank rule")
	checks.expect_eq(GubbinsRunStats.percentile_of(PackedFloat32Array(), 0.5), 0.0, "percentile_of of none is 0")
