## GPU passes: the GPU time of each pass. The regressions each check catches: a class, a method or a setting not
## registered; a run that a script awaits and never hears of (let go before it finished, or silent where nothing can be
## measured); a run that measures nothing and gives 0 rather than a reason; the render thread asked while nothing
## records; a host's own frames taken with a wrong count, time, share or state, a frame counted twice, or one that went
## missing in silence; JSON that does not parse, that writes an unknown time as a number, or that leaves out the host's
## conditions; a renderer's pass given without the renderer's marks; and the switched-off module, which must measure
## nothing and say why.
## Run with `-- --gpu-passes-off` (and `gubbins/modules/gpu_passes/enabled=false` in override.cfg) to check the
## switched-off module instead. A run on a real device needs a window (docs/gpu_passes.md, "The proofs").
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const METHODS := {
	"GubbinsGpuPasses": ["record", "is_reading"],
	"GubbinsGpuPassRun": ["begin", "add_frame", "stop", "is_recording", "get_frame_count", "get_result",
			"set_conditions", "get_conditions"],
	"GubbinsGpuPassResult": ["is_available", "get_reason_code", "get_reason", "has_renderer_passes", "get_frame_count",
			"get_missed_frames", "get_passes", "to_dictionary", "to_json"],
}
const SETTINGS := ["begin_suffix", "end_suffix", "separators", "prefix"]
const NSEC_PER_MSEC := 1_000_000
## The frames a run that measures nothing may take to say so.
const FRAMES_TO_FINISH := 10


func run(checks: Checks, tree: SceneTree) -> void:
	for type: String in METHODS:
		checks.expect(ClassDB.class_exists(type), "%s is registered" % type)
		for method: String in METHODS[type]:
			checks.expect(ClassDB.class_has_method(type, method), "%s.%s is bound" % [type, method])
	for setting: String in SETTINGS:
		checks.expect(ProjectSettings.has_setting("gubbins/gpu_passes/" + setting), "the setting %s is declared" % setting)
	if OS.get_cmdline_user_args().has("--gpu-passes-off"):
		checks.expect(not GubbinsModules.is_enabled("gpu_passes"), "GPU passes is switched off")
		await _check_unmeasured(checks, tree, GubbinsGpuPassResult.REASON_MODULE_OFF, "module_off")
		checks.expect(not GubbinsGpuPassRun.new().begin(1), "a host's run does not start either")
		return
	checks.expect(GubbinsModules.is_enabled("gpu_passes"), "GPU passes runs by default")
	checks.expect(not GubbinsGpuPasses.is_reading(), "nothing is read while nothing records")
	if RenderingServer.get_rendering_device() == null:
		await _check_unmeasured(checks, tree, GubbinsGpuPassResult.REASON_NO_RENDERING_DEVICE, "no_rendering_device")
	await _check_fed(checks, tree)
	await _check_without_renderer(checks, tree)
	await _check_stopped(checks, tree)


## A run that can measure nothing still finishes, on a later frame, with no hold on it, and says why.
func _check_unmeasured(checks: Checks, tree: SceneTree, reason: int, reason_name: String) -> void:
	var results: Array[GubbinsGpuPassResult] = []
	GubbinsGpuPasses.record(5, 0).finished.connect(func(result: GubbinsGpuPassResult) -> void: results.append(result))
	checks.expect(results.is_empty(), "a run never finishes inside the call that starts it")
	checks.expect(not GubbinsGpuPasses.is_reading(), "nothing is read where nothing can be measured")
	for frame in FRAMES_TO_FINISH:
		if not results.is_empty():
			break
		await tree.process_frame
	checks.expect_eq(results.size(), 1, "a run that can measure nothing finishes once")
	if results.is_empty():
		return
	var result := results[0]
	checks.expect(not result.is_available(), "its result is not available")
	checks.expect_eq(result.get_reason_code(), reason, "its result gives the reason")
	checks.expect(not result.get_reason().is_empty(), "and says it in words")
	var json: Dictionary = JSON.parse_string(result.to_json())
	checks.expect_eq(json["available"], false, "its JSON is not available")
	checks.expect_eq(json["reason"], reason_name, "its JSON names the reason")
	checks.expect_eq(json["renderer_passes"]["reason"], reason_name, "the renderer's passes have the same reason")
	checks.expect_eq(json["frame"], null, "its JSON has no frame time")
	checks.expect_eq(json["passes"], [], "its JSON has no passes")


## A host's frames, by hand: 10 ms each, of which the renderer's one pass takes 8 ms and a pair inside it takes 2, 4,
## none and an unknown time.
func _check_fed(checks: Checks, tree: SceneTree) -> void:
	var run := GubbinsGpuPassRun.new()
	run.conditions = {"scene": "by hand", "level": 2}
	var results: Array[GubbinsGpuPassResult] = []
	run.finished.connect(func(result: GubbinsGpuPassResult) -> void: results.append(result))
	checks.expect(run.begin(4, 1), "a host's run starts")
	checks.expect(not run.begin(4, 1), "and does not start again while it records")
	checks.expect(run.add_frame(1, _names(true), _times([0, 1, 2, 9, 9, 10])), "the warm-up takes a frame")
	checks.expect_eq(run.get_frame_count(), 0, "a frame of the warm-up is not counted")
	checks.expect(run.add_frame(2, _names(true), _times([0, 1, 2, 4, 9, 10])), "the run takes a frame")
	checks.expect(not run.add_frame(2, _names(true), _times([0, 1, 2, 4, 9, 10])), "the same frame is not taken twice")
	checks.expect(run.add_frame(4, _names(true), _times([0, 1, 2, 6, 9, 10])), "the run takes a frame after a gap")
	checks.expect(run.add_frame(5, _names(false), _times([0, 1, 9, 10])), "the run takes a frame without the pair")
	var unended := _names(true)
	unended.remove_at(3)
	checks.expect(run.add_frame(6, unended, _times([0, 1, 2, 9, 10])), "the run takes a frame with an end missing")
	checks.expect(not run.add_frame(7, _names(false), _times([0, 1, 9, 10])), "a full run takes no more")
	run.stop()
	checks.expect(results.is_empty(), "a full run finishes after the call that filled it")
	await tree.process_frame
	checks.expect_eq(results.size(), 1, "and finishes once")
	if not results.is_empty():
		_check_fed_result(checks, results[0])


func _check_fed_result(checks: Checks, result: GubbinsGpuPassResult) -> void:
	checks.expect(result.is_available() and result.has_renderer_passes(), "a fed run's result is available")
	checks.expect_eq(result.get_missed_frames(), 1, "the frame that went missing is counted")
	var json: Dictionary = JSON.parse_string(result.to_json())
	checks.expect_eq(json["conditions"], {"scene": "by hand", "level": 2.0}, "the JSON has the host's conditions")
	checks.expect_eq(json["frames"], {"asked": 4.0, "warm_up": 1.0, "recorded": 4.0, "missed": 1.0,
			"stopped_early": false}, "the JSON counts the frames")
	checks.expect_eq(json["marks"]["most_in_a_frame"], 6.0, "the JSON gives the most marks of a frame")
	checks.expect_eq(json["frame"]["samples_ms"], [10.0, 10.0, 10.0, 10.0], "the JSON gives each frame's time")
	var passes := {}
	for entry: Dictionary in json["passes"]:
		passes[entry["path"]] = entry
	checks.expect(passes.has("water/blur") and passes.has("water"), "a pair is given under its system (%s)"
			% [passes.keys()])
	if passes.has("water/blur"):
		var blur: Dictionary = passes["water/blur"]
		checks.expect_eq(blur["states"], "kkau", "each frame says whether the pass is known, absent or unknown")
		checks.expect_eq(blur["samples_ms"], [2.0, 4.0, null, null], "a time that is not known is null, never 0")
		checks.expect_eq(blur["worst_ms"], 4.0, "the worst is of the known times")
		checks.expect_near(blur["share"], 0.2, 0.0001, "the share is of the frames that know the pass")
	checks.expect(passes.has("Opaque") and passes["Opaque"]["renderer"], "the renderer's pass is given as its own")
	if passes.has("Opaque"):
		checks.expect_eq(passes["Opaque"]["samples_ms"], [8.0, 8.0, 8.0, 8.0], "the renderer's pass lasts to the next mark")
		checks.expect_eq(passes["Opaque"]["own_samples_ms"], [6.0, 4.0, 8.0, null],
				"and its own time leaves out the pair inside it")


## Without the renderer's marks the pairs are known, and the frame, the shares and the renderer's passes say why not.
func _check_without_renderer(checks: Checks, tree: SceneTree) -> void:
	var run := GubbinsGpuPassRun.new()
	checks.expect(run.begin(1), "a run starts with no warm-up by default")
	run.add_frame(0, ["water/blur|begin", "water/blur|end"], _times([1, 4]))
	await tree.process_frame
	var result := run.get_result()
	checks.expect(result != null, "a run of one frame finishes")
	if result == null:
		return
	checks.expect(result.is_available() and not result.has_renderer_passes(), "the pairs alone make a result")
	var json: Dictionary = JSON.parse_string(result.to_json())
	checks.expect_eq(json["renderer_passes"]["reason"], "no_renderer_marks", "the renderer's passes say why not")
	checks.expect_eq(json["frame"], null, "the frame's time is not known")
	for entry: Dictionary in json["passes"]:
		checks.expect_eq(entry["share"], null, "nor is the share of %s" % entry["path"])
		checks.expect_eq(entry["median_ms"], 3.0, "the time of %s is" % entry["path"])
	checks.expect_eq(json["passes"].size(), 2, "the pair and its system are given")


## A run stopped early keeps what it has; one stopped before a frame has none, and says so.
func _check_stopped(checks: Checks, tree: SceneTree) -> void:
	var run := GubbinsGpuPassRun.new()
	run.begin(3)
	run.add_frame(0, _names(false), _times([0, 1, 9, 10]))
	run.stop()
	checks.expect(run.get_result() == null, "a stopped run does not finish inside the call, so a script may await it")
	checks.expect(not run.add_frame(1, _names(false), _times([0, 1, 9, 10])), "but takes no more frames")
	await run.finished
	checks.expect(run.get_result() != null and run.get_result().is_available(), "a stopped run has a result")
	if run.get_result() != null:
		checks.expect_eq(run.get_result().to_dictionary()["frames"]["stopped_early"], true, "and says it stopped early")
	checks.expect(run.begin(3), "a run that finished starts again")
	checks.expect(run.get_result() == null, "and lets the last result go")
	run.stop()
	await run.finished
	checks.expect(run.get_result() != null and
			run.get_result().get_reason_code() == GubbinsGpuPassResult.REASON_NO_FRAMES, "a run with no frame says so")


func _names(with_pair: bool) -> PackedStringArray:
	if with_pair:
		return ["Frame Begin", "Opaque", "water/blur|begin", "water/blur|end", "Tonemap", "End"]
	return ["Frame Begin", "Opaque", "Tonemap", "End"]


func _times(msec: Array[int]) -> PackedInt64Array:
	var times: PackedInt64Array = []
	for time in msec:
		times.append(time * NSEC_PER_MSEC)
	return times
