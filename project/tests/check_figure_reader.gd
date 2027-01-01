## A script reads live figures: each has a value only while the reader is held, one that nobody measures says so, and the
## last release turns every probe and the recording of the cost scopes off. With Capture off, a cost scope is no figure.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const SCOPE := &"figure_reader_work"
const SCOPE_ID := "scope.figure_reader_work"
const WORK_USEC := 500
## Two rows of the figures, which come each quarter of a second.
const MEASURE_MSEC := 600


func run(checks: Checks, tree: SceneTree) -> void:
	var has_scopes := GubbinsModules.is_enabled("capture")
	_work() # So that the scope has a name.
	var before := Checks.frame_connections(tree)
	var reader := GubbinsFigureReader.new()
	checks.expect_eq(reader.set_ids(PackedStringArray(["frame.mean", "no_such_figure", SCOPE_ID, "gpu"])),
			PackedStringArray(["no_such_figure"] if has_scopes else ["no_such_figure", SCOPE_ID]), "an unknown figure is named")
	checks.expect(is_nan(reader.get_value("frame.mean")), "a reader that is not held has no value")
	checks.expect_eq(Checks.frame_connections(tree), before, "and no work in a frame")
	checks.expect(reader.acquire() and reader.is_held(), "a reader with figures is held")
	var end := Time.get_ticks_msec() + MEASURE_MSEC
	while Time.get_ticks_msec() < end:
		_work()
		await tree.process_frame
	checks.expect(reader.get_value("frame.mean") > 0.0, "the frame takes time (%f ms)" % reader.get_value("frame.mean"))
	if has_scopes:
		checks.expect(reader.get_value(SCOPE_ID) >= WORK_USEC / 1000.0,
				"a cost scope has its time (%f ms)" % reader.get_value(SCOPE_ID))
		checks.expect(not reader.get_summary(SCOPE_ID)["is_every_frame"],
				"the summary of a scope has a value each quarter of a second")
	if DisplayServer.get_name() == "headless":
		checks.expect(is_nan(reader.get_value("gpu")), "without a window the GPU's time is not measured, and not 0")
	var summary := reader.get_summary("frame.mean", 1.0)
	checks.expect(summary["is_every_frame"] and summary["samples"] > 2 and summary["worst"] >= summary["middle"],
			"the summary of a frame time has every frame (%s)" % summary)
	checks.expect(reader.get_summary("fps").is_empty(), "a figure that it does not read has no summary")
	reader.release()
	checks.expect(not reader.is_held() and is_nan(reader.get_value("frame.mean")), "a released reader has no value")
	checks.expect(not GubbinsScope.is_recording(), "the cost scopes do not record any more")
	checks.expect(not GubbinsProbes.get_shared().is_any_on(), "no probe is left on")
	checks.expect_eq(Checks.frame_connections(tree), before, "nor a frame signal connected")


func _work() -> void:
	GubbinsScope.begin(SCOPE)
	OS.delay_usec(WORK_USEC)
	GubbinsScope.end()
