## Capture: cost scopes, their figures, captures and their export. The regressions each check catches: a class, a
## static method or a Project Setting not registered, or a setting with the wrong default; the native helper's method
## hashes no longer matching the engine's binds; a scope that records while nothing holds the recording; the recording
## not started by a capture, or left on after it; a scope on the main thread or on a worker thread not reaching a
## capture, or reaching it with the wrong thread; nesting lost; an end with no scope open, or a scope left open as a
## frame ends, that crashes or goes uncounted; a capture that does not stop itself when its frames or spans are full,
## or does not say why; a capture that leaves the sampler, a probe or a frame signal behind; a scope figure that does
## not turn the recording on while read, off once let go, or that a rule cannot read; the three files not written,
## not parseable, missing a column or a required trace field, out of `ts` order, or unredacted; and the switched-off
## module, which must record, hold and write nothing.
## Run with `-- --capture-off` (and `gubbins/modules/capture/enabled=false` in override.cfg) to check the switched-off
## module instead. With `-- --trace-out=<path>`, the trace written is also copied to `<path>`, for the trace check
## (tools/trace_check.py).
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Guide := preload("res://tests/check_guide.gd")
const FOLDER := "user://gubbins/captures"
## The most frames a step that waits on the recording is given: a span to watch, never a timing.
const WAIT_FRAMES := 600
## The frames each check scopes in.
const SCOPED_FRAMES := 5
## Each setting the module declares and its default.
var _settings := {
	"gubbins/capture/max_frames": 3600,
	"gubbins/capture/max_spans": 262144,
}


func run(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	for setting: String in _settings:
		checks.expect(ProjectSettings.has_setting(setting), "%s is declared" % setting)
	if args.has("--capture-off"):
		await _check_switched_off(checks, tree)
		return
	checks.expect(GubbinsModules.is_enabled("capture"), "Capture runs by default")
	for setting: String in _settings:
		checks.expect_eq(ProjectSettings.get_setting(setting), _settings[setting], "%s defaults as documented" % setting)
	_check_bindings(checks)
	await _check_unheld(checks, tree)
	await _check_scopes(checks, tree, _trace_out(args))
	await _check_full(checks, tree)
	if GubbinsModules.is_enabled("diagnose"):
		await _check_figures(checks, tree)


## The path `--trace-out=<path>` names, or empty.
static func _trace_out(args: PackedStringArray) -> String:
	for arg in args:
		if arg.begins_with("--trace-out="):
			return arg.trim_prefix("--trace-out=")
	return ""


static func _recording() -> bool:
	return GubbinsScope.is_recording()


## Waits until `done` answers true, at most `WAIT_FRAMES` frames, and answers whether it did.
static func _within(tree: SceneTree, done: Callable) -> bool:
	for _frame in WAIT_FRAMES:
		if done.call():
			return true
		await tree.process_frame
	return done.call()


func _check_bindings(checks: Checks) -> void:
	for name in ["GubbinsScope", "GubbinsCapture", "GubbinsCaptureWriter"]:
		checks.expect(ClassDB.class_exists(name), "%s is registered" % name)
	for method in ["begin", "end", "is_recording", "get_names", "get_faults", "is_native_helper_bound"]:
		checks.expect(ClassDB.class_has_method("GubbinsScope", method), "GubbinsScope.%s is bound" % method)
	checks.expect(GubbinsScope.is_native_helper_bound(),
			"the native helper finds GubbinsScope.begin and end by its hashes on this engine")
	var capture := GubbinsCapture.new()
	checks.expect_eq(capture.max_frames, 3600, "a capture's most frames start at the setting")
	checks.expect_eq(capture.max_spans, 262144, "a capture's most spans start at the setting")
	checks.expect_eq(capture.get_stop_reason(), GubbinsCapture.STOP_NONE, "a new capture has not stopped")
	checks.expect(GubbinsCapture.get_counter_ids().has("draw_calls") and
			GubbinsCapture.get_counter_ids().has("nodes_processing"), "a capture keeps the board's counters")
	for id in GubbinsCapture.get_counter_ids():
		checks.expect(GubbinsFigures.has(id), "the counter %s is a figure of the catalogue" % id)


## Nothing holds the recording: a scope records nothing and interns nothing.
func _check_unheld(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsScope.is_recording(), "scopes do not record while nothing holds them")
	GubbinsScope.begin(&"check.unheld")
	GubbinsScope.end()
	GubbinsScope.end()
	await Checks.frames(tree, 2)
	checks.expect(not GubbinsScope.get_names().has("check.unheld"), "an unheld scope interns nothing")
	checks.expect_eq(int(GubbinsScope.get_faults().get("unmatched_ends", -1)), 0,
			"an unheld end with nothing open is no fault")


func _check_scopes(checks: Checks, tree: SceneTree, trace_out: String) -> void:
	var probes := GubbinsProbes.get_shared()
	var sampler_before := probes.is_sampler_on()
	var census_before := probes.is_census_on()
	var connections := Checks.frame_connections(tree)
	var capture := GubbinsCapture.new()
	var stopped: Array[int] = []
	capture.stopped.connect(func(reason: int) -> void: stopped.append(reason))
	checks.expect(capture.start(), "a capture starts while its module runs")
	checks.expect(capture.is_recording(), "it records once started")
	checks.expect(probes.is_sampler_on(), "a recording capture holds the sampler")
	checks.expect(probes.is_census_on(), "a recording capture holds the census its counters read")
	checks.expect(await _within(tree, _recording), "the recording starts as the next frame ends")

	for frame in SCOPED_FRAMES:
		GubbinsScope.begin(&"check.main")
		GubbinsScope.begin(&"check.inner")
		GubbinsScope.end()
		GubbinsScope.end()
		await tree.process_frame
	var task := WorkerThreadPool.add_task(func() -> void:
		GubbinsScope.begin(&"check.worker")
		GubbinsScope.end())
	WorkerThreadPool.wait_for_task_completion(task)
	# A path of this machine in a scope's name, and the fixed redactor's user name: the files must not keep either.
	GubbinsScope.begin(StringName(ProjectSettings.globalize_path("res://") + "check"))
	GubbinsScope.end()
	GubbinsScope.begin(&"zorbled.tick")
	GubbinsScope.end()

	# The faults: an end with nothing open, and a scope left open as a frame ends. Neither stops the game.
	GubbinsScope.end()
	GubbinsScope.begin(&"check.left_open")
	await Checks.frames(tree, 2)
	GubbinsScope.end()
	await Checks.frames(tree, 2)
	var faults := GubbinsScope.get_faults()
	checks.expect(int(faults.get("unmatched_ends", 0)) >= 1, "an end with no scope open is counted (%s)" % faults)
	checks.expect(PackedStringArray(faults.get("left_open", [])).has("check.left_open"),
			"a scope left open as a frame ends is reported by name (%s)" % faults)

	capture.stop()
	checks.expect(not capture.is_recording(), "a stopped capture records no more")
	checks.expect_eq(stopped, [GubbinsCapture.STOP_ASKED], "stop says why, once")
	checks.expect_eq(capture.get_stop_reason(), GubbinsCapture.STOP_ASKED, "its reason is kept")
	await Checks.frames(tree, 2)
	checks.expect(not GubbinsScope.is_recording(), "the last holder letting go stops the recording")
	checks.expect_eq(probes.is_sampler_on(), sampler_before, "a stopped capture lets go of the sampler")
	checks.expect_eq(probes.is_census_on(), census_before, "a stopped capture lets go of the census")
	checks.expect_eq(Checks.frame_connections(tree), connections, "a stopped capture leaves no frame signal connected")

	checks.expect(capture.get_frame_count() >= SCOPED_FRAMES, "it kept every frame it recorded (%d)" %
			capture.get_frame_count())
	checks.expect_eq(capture.get_scope_calls(&"check.main"), SCOPED_FRAMES, "each main-thread scope reached it once")
	checks.expect_eq(capture.get_scope_calls(&"check.inner"), SCOPED_FRAMES, "each nested scope reached it once")
	checks.expect_eq(capture.get_scope_calls(&"check.worker"), 1, "a worker thread's scope reached it")
	var threads := capture.get_threads()
	checks.expect(threads.size() == 2 and threads[0] == "Main thread",
			"its spans ran on the main thread and one worker (%s)" % threads)
	checks.expect(capture.get_scope_names().has("check.main"), "it names the scopes it kept")
	await _check_writer(checks, tree, capture, trace_out)


func _check_writer(checks: Checks, tree: SceneTree, capture: GubbinsCapture, trace_out: String) -> void:
	var writer := GubbinsCaptureWriter.new()
	writer.redactor = Guide.fixed_redactor()
	var written: Array = []
	writer.written.connect(func(file_names: PackedStringArray, error: int) -> void:
		written.append([file_names, error]))
	var name := writer.write(capture)
	checks.expect(RegEx.create_from_string("^capture-\\d{8}-\\d{6}(-\\d+)?$").search(name) != null,
			"an export is named by the time (%s)" % name)
	var only_csv := writer.write(capture, GubbinsCaptureWriter.FORMAT_CSV)
	checks.expect(not only_csv.is_empty() and only_csv != name, "a second export takes a name of its own")
	checks.expect(await _within(tree, func() -> bool: return not writer.is_writing()),
			"an export not waited for is announced once written")
	writer.wait()
	# Each export is announced as its own writing finishes, so the shorter may come first.
	var expected := [[PackedStringArray([name + ".csv", name + ".json", name + ".trace.json"]), OK],
			[PackedStringArray([only_csv + ".csv"]), OK]]
	checks.expect(written.size() == 2 and written.has(expected[0]) and written.has(expected[1]),
			"each export is announced once, with its files (%s)" % [written])

	var csv := FileAccess.get_file_as_string(FOLDER.path_join(name + ".csv"))
	var heading := csv.get_slice("\n", 0).split(",")
	checks.expect(heading.slice(0, 7) == PackedStringArray(["Frame", "TimeInSeconds", "MsBetweenPresents",
			"MsCPUBusy", "MsPhysics", "MsProcess", "MsDraw"]), "the CSV opens with its fixed columns (%s)" % heading)
	for id in GubbinsCapture.get_counter_ids():
		checks.expect(heading.has(id), "the CSV has a column for the counter %s" % id)
	checks.expect(heading.has("Scope:check.main") and heading.has("Scope:check.main:Calls"),
			"the CSV has each scope's time and calls")
	checks.expect_eq(csv.strip_edges().split("\n").size(), capture.get_frame_count() + 1, "the CSV has a row a frame")

	var json: Variant = JSON.parse_string(FileAccess.get_file_as_string(FOLDER.path_join(name + ".json")))

	checks.expect(json is Dictionary, "the JSON parses")
	if json is Dictionary:
		checks.expect_eq(int(json["summary"]["capture"]["frames"]), capture.get_frame_count(),
				"its summary counts the frames")
		checks.expect_eq(json["summary"]["capture"]["stopped"], "asked", "its summary says how it stopped")
		checks.expect(not String(json["summary"]["environment"]["engine"]).is_empty(), "its summary names the engine")
		checks.expect_eq(json["frames"].size(), capture.get_frame_count(), "it holds every frame")

	var trace_text := FileAccess.get_file_as_string(FOLDER.path_join(name + ".trace.json"))
	var trace: Variant = JSON.parse_string(trace_text)
	checks.expect(trace is Dictionary and trace["displayTimeUnit"] == "ms" and trace["traceEvents"] is Array,
			"the trace parses in the Trace Event Format's object form")
	if trace is Dictionary:
		_check_trace_events(checks, trace["traceEvents"])

	var json_text := FileAccess.get_file_as_string(FOLDER.path_join(name + ".json"))
	for text in [csv, json_text, trace_text]:
		checks.expect(not text.contains("zorbled"), "an export is redacted: no user name")
	for text in [json_text, trace_text]:
		checks.expect(not text.contains(ProjectSettings.globalize_path("res://")),
				"an export is redacted: no path of this machine in a scope's name")

	if not trace_out.is_empty():
		var copy := FileAccess.open(trace_out, FileAccess.WRITE)
		checks.expect(copy != null, "the trace is copied to %s" % trace_out)
		if copy != null:
			copy.store_string(trace_text)
			copy.close()
	for file in [name + ".csv", name + ".json", name + ".trace.json", only_csv + ".csv"]:
		DirAccess.remove_absolute(FOLDER.path_join(file))


func _check_trace_events(checks: Checks, events: Array) -> void:
	var last_ts := -1.0
	var metadata := true
	var whole := true
	var ordered := true
	var scopes := {}
	for event: Dictionary in events:
		for field in ["name", "ph", "ts", "pid", "tid"]:
			whole = whole and event.has(field)
		if event["ph"] == "M":
			ordered = ordered and metadata
			continue
		metadata = false
		ordered = ordered and float(event["ts"]) >= last_ts
		last_ts = float(event["ts"])
		if event["ph"] == "X":
			whole = whole and event.has("dur") and float(event["dur"]) >= 0.0
			if event.get("cat", "") == "scope":
				scopes[event["name"]] = int(event["tid"])
	checks.expect(whole, "every event has the fields the format requires")
	checks.expect(ordered, "the metadata comes first, then every event in ts order")
	checks.expect(scopes.has("check.main") and scopes.has("check.worker") and
			scopes["check.main"] != scopes["check.worker"], "the main thread's and the worker's scopes are on their threads")


func _check_full(checks: Checks, tree: SceneTree) -> void:
	var frames := GubbinsCapture.new()
	frames.max_frames = 3
	var stopped: Array[int] = []
	frames.stopped.connect(func(reason: int) -> void: stopped.append(reason))
	frames.start()
	checks.expect(await _within(tree, func() -> bool: return not stopped.is_empty()),
			"a capture stops itself once its frames are full")
	checks.expect_eq(stopped, [GubbinsCapture.STOP_FRAMES_FULL], "and says why")
	checks.expect_eq(frames.get_frame_count(), 3, "it holds its most frames, no more")
	checks.expect(not frames.is_recording(), "it records no more")

	var spans := GubbinsCapture.new()
	spans.max_spans = 2
	var spans_stopped: Array[int] = []
	spans.stopped.connect(func(reason: int) -> void: spans_stopped.append(reason))
	spans.start()
	await _within(tree, _recording)
	for frame in 4:
		GubbinsScope.begin(&"check.full")
		GubbinsScope.end()
		await tree.process_frame
	checks.expect(await _within(tree, func() -> bool: return not spans_stopped.is_empty()),
			"a capture stops itself once its spans are full")
	checks.expect_eq(spans_stopped, [GubbinsCapture.STOP_SPANS_FULL], "and says why")
	checks.expect_eq(spans.get_span_count(), 2, "it keeps the spans of whole frames only, no more than its most")
	await Checks.frames(tree, 2)
	checks.expect(not GubbinsScope.is_recording(), "a capture that stopped itself lets the recording go")


## A rule reading a scope figure holds the recording while it is held, and raises on it.
func _check_figures(checks: Checks, tree: SceneTree) -> void:
	checks.expect(GubbinsFigures.has("scope.check.figure"), "a scope figure resolves by its name")
	checks.expect_eq(int(GubbinsFigures.describe("scope.check.figure").get("unit", -1)),
			GubbinsRowSpec.UNIT_MILLISECONDS, "a scope's time is in milliseconds")
	checks.expect(GubbinsFigures.has("scope.check.figure.calls"), "its calls figure resolves")
	checks.expect(GubbinsFigures.get_ids().has("scope.check.figure.calls"), "the catalogue lists the scope's figures")
	var diagnosis := GubbinsDiagnosis.new()
	var rule := GubbinsRule.new()
	rule.id = "TEST-SCOPE-001"
	rule.title = &"TEST-SCOPE-001"
	rule.trigger = "scope.check.figure.calls > 0"
	var rules: Array[GubbinsRule] = [rule]
	diagnosis.rules = rules
	diagnosis.reload()
	checks.expect(diagnosis.get_problems().is_empty(), "a rule reads a scope figure (%s)" % diagnosis.get_problems())
	await Checks.frames(tree, 2)
	checks.expect(not GubbinsScope.is_recording(), "an unheld rule on a scope figure records nothing")
	diagnosis.acquire()
	checks.expect(await _within(tree, _recording), "holding a scope figure turns the recording on")
	var raised := false
	for _frame in WAIT_FRAMES:
		GubbinsScope.begin(&"check.figure")
		GubbinsScope.end()
		await tree.process_frame
		if not diagnosis.get_findings().is_empty():
			raised = true
			break
	checks.expect(raised, "a rule on a scope's calls raises while the scope runs")
	diagnosis.release()
	checks.expect(not GubbinsScope.is_recording(), "letting the last holder go turns the recording off")


## With Capture off, nothing of it works: no recording, no capture, no export, no hold.
func _check_switched_off(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsModules.is_enabled("capture"), "Capture is switched off")
	var probes := GubbinsProbes.get_shared()
	var sampler_before := probes.is_sampler_on()
	var connections := Checks.frame_connections(tree)
	var capture := GubbinsCapture.new()
	checks.expect(not capture.start(), "a capture cannot start while Capture is off")
	checks.expect(not capture.is_recording(), "it records nothing")
	GubbinsScope.begin(&"check.off")
	GubbinsScope.end()
	await Checks.frames(tree, 3)
	checks.expect(not GubbinsScope.is_recording(), "scopes never record while Capture is off")
	checks.expect(GubbinsScope.get_names().is_empty(), "no name is interned")
	checks.expect(GubbinsScope.get_faults().is_empty(), "there is no recording to fault")
	checks.expect_eq(capture.get_frame_count(), 0, "a capture that never started holds no frame")
	checks.expect(GubbinsCaptureWriter.new().write(capture).is_empty(), "nothing is written")
	checks.expect(not GubbinsFigures.has("scope.check.off"), "no scope figure resolves")
	checks.expect_eq(GubbinsFigures.get_missing_module("scope.check.off"), "capture",
			"a scope figure is left out quietly, its module named")
	checks.expect_eq(probes.is_sampler_on(), sampler_before, "nothing holds the sampler for it")
	checks.expect_eq(Checks.frame_connections(tree), connections, "nothing connects to a frame signal for it")
