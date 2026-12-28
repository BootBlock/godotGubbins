## Capture: cost scopes, their figures, captures and their export. The regressions each check catches: a class, a
## static method or a Project Setting not registered, or a setting with the wrong default; the native helper's method
## hashes no longer matching the engine's binds; a scope that records while nothing holds the recording; the recording
## not started by a capture, or left on after it; a scope on the main thread or on a worker thread not reaching a
## capture, or reaching it with the wrong thread; nesting lost; an end with no scope open, or a scope left open as a
## frame ends, that crashes or goes uncounted; a capture that does not stop itself when its frames or spans are full,
## or does not say why; a capture that leaves the sampler, a probe or a frame signal behind; a scope figure that does
## not turn the recording on while read, off once let go, or that a rule cannot read; a scope's name interned because
## its figure is asked for, or its notes still worked out once their last reader has let go; a call that notes an object,
## elements or a result with nothing holding the recording and yet records or faults; a note figure that takes a freed,
## hidden, unparented or out-of-view object for a seen one (or a seen one for unseen), judges what no view can or a
## 2D object by its origin where what it draws is elsewhere, misses an
## unchanged result (that of a scope that skips frames among them) or takes a new one for it, or gives a scaling from
## one size; an own time that holds a nested scope's or a worker's; notes past their room not reported; the three files not written,
## not parseable, missing a column or a required trace field, out of `ts` order, or unredacted (a scope's name that is
## an absolute path left in the CSV's heading among them); the hitch recorder held while no panel or overlay is open,
## while its setting is off or its module is, or not let go when they close; a planted spike not caught, or caught
## without its context (its scope as the top scope, the scene, the pre-roll and post-roll), its marker's tooltip not
## naming it, or its export unwritten or out of the trace format; and the switched-off module, which must record, hold
## and write nothing.
## Run with `-- --capture-off` (and `gubbins/modules/capture/enabled=false` in override.cfg) to check the switched-off
## module instead. With `-- --trace-out=<path>`, the trace written is also copied to `<path>`, and with
## `-- --hitch-trace-out=<path>` the planted hitch's trace, for the trace check (tools/trace_check.py).
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Guide := preload("res://tests/check_guide.gd")
const FOLDER := "user://gubbins/captures"
## The most frames a step that waits on the recording is given: a span to watch, never a timing.
const WAIT_FRAMES := 600
## The frames each check scopes in.
const SCOPED_FRAMES := 5
## A scope's name that is an absolute path starting with a slash: every export must redact it.
const PATH_SCOPE := &"/tmp/gubbins-check/scope"
const HITCHES_SETTING := "gubbins/capture/hitches"
const HITCH_KEEP_SETTING := "gubbins/capture/hitch_keep"
const HITCH_SPANS_SETTING := "gubbins/capture/hitch_max_spans"
## The planted spike: one frame held this long inside a named scope, far past any headless frame's median.
const SPIKE_MSEC := 150
## The frames the spike lasts at least, so it stands out where a busy machine makes every frame long.
const SPIKE_FRAMES := 4
## The most samples a graph holds back: a quarter of the 600 it has.
const MOST_HELD_BACK := 150
## How often the check looks for the mark over the frames those take, and the pixels between two lines it looks along:
## less than a graph's height.
const LOOKS := 5
const LOOK_STEP := 16
## The hitches kept while the planted one is looked for, and the spans of each. Every stall of a busy machine is a hitch
## too, at most one in two frames. So these hold every one from the planted hitch to the last look, and none pushes it
## out.
const HITCHES_KEPT := MOST_HELD_BACK
const HITCH_SPANS := 1024
const SPIKE_SCOPE := &"check.hitch"
## The scene the planted spike's hitch must name as current.
const HITCH_SCENE := "res://tests/hitch_scene.tscn"
## The longest interval between two draws of a figure: a graph draws four times a second.
const LONGEST_DUE_USEC := 1_000_000
## A frame of the step the panel is worked at for its graph to draw again.
const STEP_USEC := 10_000
## Each setting the module declares and its default.
var _settings := {
	"gubbins/capture/max_frames": 3600,
	"gubbins/capture/max_spans": 262144,
	"gubbins/capture/hitches": true,
	"gubbins/capture/hitch_factor": 2.5,
	"gubbins/capture/hitch_min_ms": 8.0,
	"gubbins/capture/hitch_pre_roll": 120,
	"gubbins/capture/hitch_post_roll": 30,
	"gubbins/capture/hitch_max_spans": 8192,
	"gubbins/capture/hitch_keep": 16,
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
	await _check_scopes(checks, tree, _arg(args, "--trace-out="))
	await _check_full(checks, tree)
	await _check_unheld_notes(checks, tree)
	if GubbinsModules.is_enabled("redline"):
		await _check_hitch_holds(checks, tree)
		await _check_planted_hitch(checks, tree, _arg(args, "--hitch-trace-out="))
	else:
		await _check_hitches_without_boards(checks, tree)
	if GubbinsModules.is_enabled("diagnose"):
		await _check_figures(checks, tree)
		await _check_notes_let_go(checks, tree)
		await _check_notes(checks, tree)


## The value of the argument `<prefix><value>` (`--trace-out=`), or empty.
static func _arg(args: PackedStringArray, prefix: String) -> String:
	for arg in args:
		if arg.begins_with(prefix):
			return arg.trim_prefix(prefix)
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
	for name in ["GubbinsScope", "GubbinsCapture", "GubbinsCaptureWriter", "GubbinsHitchRecorder", "GubbinsHitch"]:
		checks.expect(ClassDB.class_exists(name), "%s is registered" % name)
	checks.expect(ClassDB.class_has_method("GubbinsCaptureWriter", "write_hitch"), "a hitch can be exported")
	checks.expect(GubbinsFigures.has("hitches"), "the hitches figure is in the catalogue")
	for method in ["begin", "begin_for", "elements", "end", "end_with", "end_with_hash", "is_recording", "get_names",
			"get_faults", "is_native_helper_bound"]:
		checks.expect(ClassDB.class_has_method("GubbinsScope", method), "GubbinsScope.%s is bound" % method)
	checks.expect(GubbinsScope.is_native_helper_bound(),
			"the native helper finds the methods of GubbinsScope it calls by its hashes on this engine")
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
	checks.expect(not GubbinsHitchRecorder.get_shared().is_held(),
			"nothing holds the hitch recorder while no panel or overlay is open")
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
	# A path that starts with a slash, first among the names this check adds (so its CSV heading follows no other path,
	# which a redaction of the whole line would take with it); a path of this machine; and the fixed redactor's user
	# name: the files must keep none of them.
	GubbinsScope.begin(PATH_SCOPE)
	GubbinsScope.end()
	GubbinsScope.begin(StringName(ProjectSettings.globalize_path("res://") + "check"))
	GubbinsScope.end()
	GubbinsScope.begin(&"zorbled.tick")
	GubbinsScope.end()
	GubbinsScope.begin(&"Can't log in, password='abc\nswordfish'")
	GubbinsScope.end()
	GubbinsScope.begin(&"RefreshToken")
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
	checks.expect(heading.has("Scope:RefreshToken:Calls"), "a scope that only speaks of a secret keeps its columns")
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
		checks.expect(not text.contains("swordfish"), "an export is redacted: no secret in a scope's name")
		checks.expect(not text.contains(ProjectSettings.globalize_path("res://")),
				"an export is redacted: no path of this machine in a scope's name")
		# Inside a finished text a path is seen only after a space, a bracket or a quote: never after `Scope:`.
		checks.expect(not text.contains(String(PATH_SCOPE).get_base_dir()),
				"an export is redacted: no absolute path in a scope's name, the CSV's heading included")

	if not trace_out.is_empty():
		var copy := FileAccess.open(trace_out, FileAccess.WRITE)
		checks.expect(copy != null, "the trace is copied to %s" % trace_out)
		if copy != null:
			copy.store_string(trace_text)
			copy.close()
	for file in [name + ".csv", name + ".json", name + ".trace.json", only_csv + ".csv"]:
		DirAccess.remove_absolute(FOLDER.path_join(file))


## The events hold the fields, the order and, for each scope in `scopes`, a span on its thread.
func _check_trace_events(checks: Checks, events: Array, scopes_expected: Array = []) -> void:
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
	if scopes_expected.is_empty():
		checks.expect(scopes.has("check.main") and scopes.has("check.worker") and
				scopes["check.main"] != scopes["check.worker"],
				"the main thread's and the worker's scopes are on their threads")
	for scope: String in scopes_expected:
		checks.expect(scopes.has(scope), "the trace has the scope %s's spans" % scope)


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


## With nothing holding the recording, the calls that note something record nothing, intern nothing and fault nothing. It
## runs after a recording, so the main thread has its place in it, where an end that did not test the switch would count
## as one with no scope open.
func _check_unheld_notes(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsScope.is_recording(), "nothing holds the recording before the unheld notes")
	var names := GubbinsScope.get_names()
	var faults := GubbinsScope.get_faults()
	var subject := Node.new()
	GubbinsScope.begin_for(&"check.unheld_notes", subject)
	GubbinsScope.elements(10)
	GubbinsScope.end_with("a result")
	GubbinsScope.begin_for(&"check.unheld_notes", null)
	GubbinsScope.end_with_hash(7)
	subject.free()
	await Checks.frames(tree, 2)
	checks.expect_eq(GubbinsScope.get_names(), names, "an unheld scope that notes something interns nothing")
	checks.expect_eq(GubbinsScope.get_faults(), faults, "an unheld end with a result is no fault")


## A rule reading a scope figure holds the recording while it is held, and raises on it.
func _check_figures(checks: Checks, tree: SceneTree) -> void:
	checks.expect(GubbinsFigures.has("scope.check.figure"), "a scope figure resolves by its name")
	checks.expect_eq(int(GubbinsFigures.describe("scope.check.figure").get("unit", -1)),
			GubbinsRowSpec.UNIT_MILLISECONDS, "a scope's time is in milliseconds")
	checks.expect(GubbinsFigures.has("scope.check.figure.calls"), "its calls figure resolves")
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
	await Checks.frames(tree, 2)
	checks.expect(not GubbinsScope.get_names().has("check.figure"),
			"a scope's name is not interned because its figure is asked for or held")
	var raised := false
	for _frame in WAIT_FRAMES:
		GubbinsScope.begin(&"check.figure")
		GubbinsScope.end()
		await tree.process_frame
		if not diagnosis.get_findings().is_empty():
			raised = true
			break
	checks.expect(raised, "a rule on a scope's calls raises while the scope runs")
	checks.expect(GubbinsFigures.get_ids().has("scope.check.figure.calls"),
			"the catalogue lists the figures of a scope that has run")
	diagnosis.release()
	checks.expect(not GubbinsScope.is_recording(), "letting the last holder go turns the recording off")


## Once the last reader of a scope's note figures lets go, a recording held by something else works no notes out for it:
## more objects than a frame has room to judge are then no fault.
func _check_notes_let_go(checks: Checks, tree: SceneTree) -> void:
	var rule := GubbinsRule.new()
	rule.id = "TEST-SCOPE-003"
	rule.title = &"TEST-SCOPE-003"
	rule.trigger = "scope.check.let_go.unseen > 200"
	var rules: Array[GubbinsRule] = [rule]
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.rules = rules
	diagnosis.reload()
	diagnosis.acquire()
	await _within(tree, _recording)
	GubbinsScope.begin(&"check.let_go")
	GubbinsScope.end()
	await Checks.frames(tree, 2)
	var capture := GubbinsCapture.new()
	capture.start()
	diagnosis.release()
	await Checks.frames(tree, 2)
	checks.expect(GubbinsScope.is_recording(), "the capture goes on recording once the figure is let go")
	var subjects: Array[RefCounted] = []
	for _index in 8193:
		var subject := RefCounted.new()
		subjects.append(subject)
		GubbinsScope.begin_for(&"check.let_go", subject)
		GubbinsScope.end()
	await Checks.frames(tree, 2)
	checks.expect_eq(capture.get_scope_calls(&"check.let_go"), 8193, "the capture kept each call")
	checks.expect_eq(GubbinsScope.get_faults().get("notes_overflowed"), false,
			"a note figure let go leaves nothing worked out for its scope")
	capture.stop()


## The note figures over a small fed case, read as a rule's evidence: each object is worked for once a frame by a scope
## of its own, and each reads as seen (0), unseen (100) or not judged (NAN).
func _check_notes(checks: Checks, tree: SceneTree) -> void:
	var prefix := "scope.check.note."
	checks.expect_eq(int(GubbinsFigures.describe(prefix + "work.unseen").get("unit", -1)), GubbinsRowSpec.UNIT_PERCENT,
			"a scope's unseen calls are in percent")

	var stage := Node.new()
	tree.root.add_child(stage)
	var camera := Camera3D.new()
	stage.add_child(camera)
	camera.make_current()
	var off_tree := Node3D.new()
	var subjects := {
		"off_tree": off_tree,
		"no_node": RefCounted.new(),
		"plain": stage,
		"ahead": _placed(stage, Node3D.new(), Vector3(0, 0, -5)),
		"behind": _placed(stage, Node3D.new(), Vector3(0, 0, 5)),
		"hidden": _placed(stage, Node3D.new(), Vector3(0, 0, -5)),
		"near": _placed(stage, _box(100.0), Vector3(0, 0, -20)),
		"far": _placed(stage, _box(10.0), Vector3(0, 0, -20)),
		# Behind the camera itself, with what it draws in view: a first-person player and its weapon.
		"carrier": _placed(stage, Node3D.new(), Vector3(0, 0, 5)),
		"control": Control.new(),
		"control_off": Control.new(),
		# In view though its origin is not, and the other way round.
		"sprite_edge": _sprite(Vector2(-100, 20)),
		"sprite_off": _sprite(Vector2(-900, 20)),
		"mob": Node2D.new(),
		"mob_off": Node2D.new(),
		"empty": Node2D.new(),
		"empty_off": Node2D.new(),
		"line": Line2D.new(),
		"line_off": Line2D.new(),
		"board": _placed(stage, Node3D.new(), Vector3(0, 0, 5)),
		# Out of view as far as its place says, with something to draw that its place does not.
		"drawn": Node2D.new(),
		"scripted": _drawn_by_script(),
		"clipped": Control.new(),
		"tiles": TileMapLayer.new(),
		"repeated": _sprite(Vector2(-900, -900)),
	}
	subjects["hidden"].visible = false
	_placed(subjects["carrier"], _box(100.0), Vector3(0, 0, -10))
	for name: String in ["control", "control_off"]:
		stage.add_child(subjects[name])
		subjects[name].size = Vector2(50, 50)
	subjects["control_off"].position = Vector2(-500, -500)
	for name: String in ["sprite_edge", "sprite_off", "mob", "mob_off", "empty", "empty_off", "line", "line_off",
			"drawn", "scripted", "clipped", "tiles"]:
		stage.add_child(subjects[name])
	for name: String in ["mob", "mob_off", "empty_off", "line", "line_off", "drawn", "scripted", "clipped", "tiles"]:
		subjects[name].position = Vector2(-900, -900)
	subjects["mob"].add_child(_sprite(Vector2(920, 920)))
	subjects["mob_off"].add_child(_sprite(Vector2(-50, 0)))
	subjects["line"].points = PackedVector2Array([Vector2.ZERO, Vector2(1000, 1000)])
	subjects["line_off"].points = PackedVector2Array([Vector2.ZERO, Vector2(50, 50)])
	var panel := Control.new()
	panel.size = Vector2(50, 50)
	subjects["board"].add_child(panel)
	for name: String in ["drawn", "clipped"]:
		subjects[name].draw.connect(func() -> void: pass)
	subjects["clipped"].clip_contents = true
	var strip := Parallax2D.new()
	strip.repeat_size = Vector2(1000, 0)
	stage.add_child(strip)
	strip.add_child(subjects["repeated"])
	var expected := {
		"freed": 100.0, "off_tree": 100.0, "no_node": NAN, "plain": NAN, "ahead": 0.0, "behind": 100.0, "hidden": 100.0,
		"near": 0.0, "far": 100.0, "carrier": 0.0, "control": 0.0, "control_off": 100.0,
		"sprite_edge": 0.0, "sprite_off": 100.0, "mob": 0.0, "mob_off": 100.0, "empty": 0.0, "empty_off": 100.0,
		"line": 0.0, "line_off": 100.0, "board": 0.0, "drawn": NAN, "scripted": NAN, "clipped": 100.0, "tiles": NAN,
		"repeated": NAN,
	}

	var ids := PackedStringArray()
	for figure: String in ["unseen", "unchanged", "elements", "scaling"]:
		ids.append(prefix + "work." + figure)
	ids.append(prefix + "changing.unchanged")
	ids.append(prefix + "cadence.unchanged")
	for name: String in ["outer", "inner", "worker"]:
		ids.append(prefix + name)
		ids.append(prefix + name + ".own")
	for name: String in expected:
		ids.append(prefix + name + ".unseen")
	var rule := GubbinsRule.new()
	rule.id = "TEST-SCOPE-002"
	rule.title = &"TEST-SCOPE-002"
	# A scope that runs every third frame: its results are compared with its own last, not with the frame before's.
	rule.trigger = "scope.check.note.cadence.unchanged > 50"
	rule.evidence = ids
	var rules: Array[GubbinsRule] = [rule]
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.rules = rules
	diagnosis.reload()
	checks.expect(diagnosis.get_problems().is_empty(), "a rule reads the note figures (%s)" % diagnosis.get_problems())
	diagnosis.acquire()
	checks.expect(await _within(tree, _recording), "holding a note figure turns the recording on")
	var frame := 0
	while diagnosis.get_findings().is_empty() and frame < WAIT_FRAMES * 10:
		GubbinsScope.begin(&"check.note.work")
		GubbinsScope.elements(10)
		GubbinsScope.end_with([1, "the same", 2.5])
		GubbinsScope.begin(&"check.note.changing")
		GubbinsScope.end_with(frame)
		if frame % 3 == 0:
			GubbinsScope.begin(&"check.note.cadence")
			GubbinsScope.end_with("still the same")
		GubbinsScope.begin(&"check.note.outer")
		GubbinsScope.begin(&"check.note.inner")
		OS.delay_usec(500)
		GubbinsScope.end()
		GubbinsScope.end()
		WorkerThreadPool.wait_for_task_completion(WorkerThreadPool.add_task(func() -> void:
			GubbinsScope.begin(&"check.note.worker")
			GubbinsScope.end()))
		for name: String in subjects:
			GubbinsScope.begin_for(StringName("check.note." + name), subjects[name])
			GubbinsScope.end()
		var freed := Node.new()
		GubbinsScope.begin_for(&"check.note.freed", freed)
		GubbinsScope.end()
		freed.free()
		frame += 1
		await tree.process_frame
	var findings := diagnosis.get_findings()
	checks.expect(not findings.is_empty(),
			"a rule on the unchanged results of a scope that runs now and then raises while they stay the same")
	if not findings.is_empty():
		var evidence: Dictionary = findings[0].get_evidence()
		checks.expect(evidence[prefix + "work.unchanged"] > 50.0, "a scope that runs each frame reads unchanged too (%s)" %
				evidence[prefix + "work.unchanged"])
		checks.expect_eq(evidence[prefix + "work.elements"], 10.0, "a scope's elements read as the mean a call")
		checks.expect(is_nan(evidence[prefix + "work.scaling"]), "one size of work tells no scaling")
		checks.expect(is_nan(evidence[prefix + "work.unseen"]), "calls for no object are neither seen nor unseen")
		checks.expect_eq(evidence[prefix + "changing.unchanged"], 0.0,
				"a result that changes each frame is never unchanged")
		# The wait is in the inner scope: it is in the outer's time, and in the outer's own time not at all.
		var inner: float = evidence[prefix + "inner"]
		checks.expect(evidence[prefix + "outer"] >= inner and evidence[prefix + "outer.own"] < inner * 0.5,
				"a scope's own time leaves out the scopes nested in it (%s of %s, %s nested)" % [
				evidence[prefix + "outer.own"], evidence[prefix + "outer"], inner])
		checks.expect(inner > 0.0 and absf(evidence[prefix + "inner.own"] - inner) < 0.01,
				"a scope with none nested in it has all its time as its own (%s of %s)" % [
				evidence[prefix + "inner.own"], inner])
		checks.expect(not is_nan(evidence[prefix + "worker"]) and is_nan(evidence[prefix + "worker.own"]),
				"a scope that ran on another thread alone has no time of its own on the main thread")
		for name: String in expected:
			var share: float = evidence[prefix + name + ".unseen"]
			checks.expect(is_nan(share) if is_nan(expected[name]) else share == expected[name],
					"the object %s is judged (unseen %s, expected %s)" % [name, share, expected[name]])
	checks.expect(GubbinsFigures.get_ids().has(prefix + "work.scaling"), "the catalogue lists the note figures")
	checks.expect_eq(GubbinsScope.get_faults().get("notes_overflowed"), false, "a frame's notes fit")

	# More results than there is room to keep, over two frames: the fault is counted and the game goes on.
	for scope: StringName in [&"check.note.work", &"check.note.changing"]:
		for result in 8193:
			GubbinsScope.begin(scope)
			GubbinsScope.end_with(result)
		await tree.process_frame
	await Checks.frames(tree, 2)
	checks.expect_eq(GubbinsScope.get_faults().get("notes_overflowed"), true,
			"notes past their room are a fault")
	diagnosis.release()
	checks.expect(not GubbinsScope.is_recording(), "letting the note figures go turns the recording off")
	off_tree.free()
	tree.root.remove_child(stage)
	stage.free()


## `node`, made a child of `parent` at `place`.
static func _placed(parent: Node, node: Node3D, place: Vector3) -> Node3D:
	node.position = place
	parent.add_child(node)
	return node


## A box one metre a side, drawn up to `range_end` metres away.
static func _box(range_end: float) -> MeshInstance3D:
	var box := MeshInstance3D.new()
	box.mesh = BoxMesh.new()
	box.visibility_range_end = range_end
	return box


## A sprite 400 pixels a side centred on `place`.
static func _sprite(place: Vector2) -> Sprite2D:
	var texture := PlaceholderTexture2D.new()
	texture.size = Vector2(400, 400)
	var sprite := Sprite2D.new()
	sprite.texture = texture
	sprite.position = place
	return sprite


## A node whose script draws.
static func _drawn_by_script() -> Node2D:
	var script := GDScript.new()
	script.source_code = "extends Node2D\n\n\nfunc _draw() -> void:\n\tpass\n"
	script.reload()
	var node := Node2D.new()
	node.set_script(script)
	return node


## An overlay of `ids` pinned, of its own pins.
static func _overlay_of(ids: PackedStringArray) -> GubbinsOverlay:
	var pins := GubbinsPins.new()
	pins.ids = ids
	var overlay := GubbinsOverlay.new()
	overlay.pins = pins
	return overlay


## A panel of one tab of `ids`.
static func _panel_of(ids: PackedStringArray) -> GubbinsPanelView:
	var tab := GubbinsLayoutTab.new()
	tab.title_key = &"Hitches"
	tab.items = ids
	var tabs: Array[GubbinsLayoutTab] = [tab]
	var layout := GubbinsLayout.new()
	layout.tabs = tabs
	var panel := GubbinsPanelView.new()
	panel.layout = layout
	panel.size = Vector2(420, 320)
	return panel


static func _free_board(board: GubbinsBoard) -> void:
	board.get_parent().remove_child(board)
	board.free()


## The hitch recorder is held only while a panel or an overlay is open, and only while its setting is on.
func _check_hitch_holds(checks: Checks, tree: SceneTree) -> void:
	var recorder := GubbinsHitchRecorder.get_shared()
	var probes := GubbinsProbes.get_shared()
	var sampler_before := probes.is_sampler_on()
	var connections := Checks.frame_connections(tree)
	checks.expect(not recorder.is_held(), "the hitch recorder is not held with every board closed")

	ProjectSettings.set_setting(HITCHES_SETTING, false)
	var unset := _overlay_of(PackedStringArray(["fps"]))
	tree.root.add_child(unset)
	await Checks.frames(tree, 3)
	checks.expect(unset.is_active(), "an overlay shows with the hitch recorder switched off")
	checks.expect(not recorder.is_held(), "an open overlay does not hold the hitch recorder with its setting off")
	checks.expect(not GubbinsScope.is_recording(), "nothing records for the hitch recorder with its setting off")
	_free_board(unset)
	ProjectSettings.set_setting(HITCHES_SETTING, true)

	var panel := _panel_of(PackedStringArray(["fps"]))
	tree.root.add_child(panel)
	await Checks.frames(tree, 2)
	checks.expect(recorder.is_held(), "an open panel holds the hitch recorder")
	checks.expect(await _within(tree, _recording), "the hitch recorder turns the scopes' recording on")
	var overlay := _overlay_of(PackedStringArray(["fps"]))
	tree.root.add_child(overlay)
	panel.visible = false
	await Checks.frames(tree, 2)
	checks.expect(recorder.is_held(), "an open overlay holds it while the panel is hidden")
	_free_board(overlay)
	checks.expect(not recorder.is_held(), "closing the last board lets the hitch recorder go")
	await Checks.frames(tree, 2)
	checks.expect(not GubbinsScope.is_recording(), "the hitch recorder let go stops the recording")
	panel.visible = true
	await Checks.frames(tree, 2)
	checks.expect(recorder.is_held(), "a panel shown again holds it again")
	_free_board(panel)
	await Checks.frames(tree, 2)
	checks.expect(not recorder.is_held(), "a panel taken out of the tree lets it go")
	checks.expect_eq(probes.is_sampler_on(), sampler_before, "the hitch recorder let go leaves the sampler as it was")
	checks.expect_eq(Checks.frame_connections(tree), connections, "it leaves no frame signal connected")


## With Redline off no board works, so nothing holds the hitch recorder however many are open.
func _check_hitches_without_boards(checks: Checks, tree: SceneTree) -> void:
	var overlay := _overlay_of(PackedStringArray(["fps", "hitches"]))
	tree.root.add_child(overlay)
	await Checks.frames(tree, 3)
	checks.expect(not GubbinsHitchRecorder.get_shared().is_held(),
			"an overlay holds no hitch recorder while Redline is off")
	checks.expect(not GubbinsScope.is_recording(), "nothing records for the hitch recorder while Redline is off")
	_free_board(overlay)


## One frame held `SPIKE_MSEC` or longer inside a named scope, after the warm-up, with a panel and an overlay open: the recorder
## catches it with its context and the panel marks it. A deterministic correctness check, not a timing: it asserts the
## hitch is there and what it says, never a figure.
func _check_planted_hitch(checks: Checks, tree: SceneTree, hitch_trace_out: String) -> void:
	var recorder := GubbinsHitchRecorder.get_shared()
	recorder.clear()
	var keep_before: int = ProjectSettings.get_setting(HITCH_KEEP_SETTING)
	var spans_before: int = ProjectSettings.get_setting(HITCH_SPANS_SETTING)
	ProjectSettings.set_setting(HITCH_KEEP_SETTING, HITCHES_KEPT)
	ProjectSettings.set_setting(HITCH_SPANS_SETTING, HITCH_SPANS)
	var previous_scene := tree.current_scene
	var scene := Node.new()
	scene.scene_file_path = HITCH_SCENE
	tree.root.add_child(scene)
	tree.current_scene = scene
	var panel := _panel_of(PackedStringArray(["graph.frame", "hitches"]))
	var overlay := _overlay_of(PackedStringArray(["hitches"]))
	tree.root.add_child(panel)
	tree.root.add_child(overlay)
	var recorded: Array[GubbinsHitch] = []
	recorder.hitch_recorded.connect(func(hitch: GubbinsHitch) -> void: recorded.append(hitch))
	checks.expect(await _within(tree, recorder.is_warmed_up), "the hitch recorder warms up while a board is open")

	await tree.process_frame
	GubbinsScope.begin(SPIKE_SCOPE)
	OS.delay_msec(maxi(SPIKE_MSEC, ceili(SPIKE_FRAMES * 1000.0 / maxf(Engine.get_frames_per_second(), 1.0))))
	GubbinsScope.end()
	var planted := func() -> GubbinsHitch:
		for hitch in recorded:
			var top: Array = hitch.get_top_scopes()
			if not top.is_empty() and top[0]["name"] == String(SPIKE_SCOPE):
				return hitch
		return null
	checks.expect(await _within(tree, func() -> bool: return planted.call() != null),
			"the planted spike is recorded as a hitch, its scope the costliest")
	var hitch: GubbinsHitch = planted.call()
	if hitch != null:
		checks.expect(recorder.get_hitches().any(func(kept: GubbinsHitch) -> bool:
				return kept.get_frame() == hitch.get_frame()), "the recorder keeps the hitch it announced")
		checks.expect_eq(hitch.get_scene_path(), HITCH_SCENE, "the hitch names the scene that was current")
		checks.expect_eq(hitch.get_pre_roll_frames(), 120, "it keeps the pre-roll's frames before it")
		checks.expect(hitch.get_first_frame() <= hitch.get_frame()
				and hitch.get_frame() < hitch.get_first_frame() + hitch.get_run_frames(), "its peak lies in its run")
		# A post-roll is cut short only where its last frame is the next hitch's first (a stall of a busy machine).
		var post := hitch.get_post_roll_frames()
		var post_end := hitch.get_first_frame() + hitch.get_run_frames() + post - 1
		var next_hitch := func() -> bool:
			return recorded.any(func(later: GubbinsHitch) -> bool: return later.get_first_frame() == post_end)
		var cut_by_next := post < 30 and post > 0 and await _within(tree, next_hitch)
		checks.expect(post == 30 or cut_by_next,
				"it keeps the post-roll's frames after it, unless the next hitch ends it (%d frames)" % post)
		checks.expect(hitch.get_run_frames() >= 1, "its run holds the spike")
		checks.expect_eq(hitch.get_frame_count(), hitch.get_pre_roll_frames() + hitch.get_run_frames() +
				hitch.get_post_roll_frames(), "its frames are its pre-roll, its run and its post-roll")
		checks.expect(["physics", "process", "draw", "wait"].has(hitch.get_largest_part()),
				"it names its largest part (%s)" % hitch.get_largest_part())
		await _check_hitch_marker(checks, tree, panel)
		await _check_hitch_export(checks, tree, hitch, hitch_trace_out)

	_free_board(panel)
	_free_board(overlay)
	tree.current_scene = previous_scene
	scene.free()
	await Checks.frames(tree, 2)
	ProjectSettings.set_setting(HITCH_KEEP_SETTING, keep_before)
	ProjectSettings.set_setting(HITCH_SPANS_SETTING, spans_before)
	checks.expect(not recorder.is_held(), "the boards closed let the hitch recorder go")
	checks.expect(not GubbinsScope.is_recording(), "and the recording stops")


## The panel's frame graph marks the planted hitch: somewhere over the graph its tooltip names the hitch's scope. A graph
## holds back its newest samples, to scroll into them, so where frames are short the mark comes later. So it looks along
## the way.
func _check_hitch_marker(checks: Checks, tree: SceneTree, panel: GubbinsPanelView) -> void:
	var marked := _marks_spike(panel)
	for look in LOOKS:
		if marked:
			break
		await Checks.frames(tree, ceili(float(MOST_HELD_BACK) / LOOKS))
		marked = _marks_spike(panel)
	checks.expect(marked, "the panel's frame graph marks the hitch, its tooltip naming the hitch's top scope (%d hitches kept)"
			% GubbinsHitchRecorder.get_shared().get_hitches().size())


## Whether a tooltip over `panel` names the planted hitch's scope now.
func _marks_spike(panel: GubbinsPanelView) -> bool:
	# Worked by hand at a time when every figure is due, so no frame's real length decides whether the graph draws.
	var now := Time.get_ticks_usec() + LONGEST_DUE_USEC
	for step in panel.get_row_count():
		panel.work_at(now + step * STEP_USEC, STEP_USEC)
	for y in range(0, int(panel.size.y), LOOK_STEP):
		for x in range(0, int(panel.size.x)):
			if panel.get_tooltip(Vector2(x, y)).contains(String(SPIKE_SCOPE)):
				return true
	return false


func _check_hitch_export(checks: Checks, tree: SceneTree, hitch: GubbinsHitch, hitch_trace_out: String) -> void:
	var writer := GubbinsCaptureWriter.new()
	writer.redactor = Guide.fixed_redactor()
	var name := writer.write_hitch(hitch)
	checks.expect(RegEx.create_from_string("^hitch-\\d{8}-\\d{6}(-\\d+)?$").search(name) != null,
			"a hitch's export is named by the time (%s)" % name)
	writer.wait()
	var csv := FileAccess.get_file_as_string(FOLDER.path_join(name + ".csv"))
	checks.expect_eq(csv.strip_edges().split("\n").size(), hitch.get_frame_count() + 1, "its CSV has a row a frame")
	checks.expect(csv.get_slice("\n", 0).split(",").has("Scope:" + String(SPIKE_SCOPE)), "its CSV has the spike's scope")
	var json: Variant = JSON.parse_string(FileAccess.get_file_as_string(FOLDER.path_join(name + ".json")))
	checks.expect(json is Dictionary and json["summary"].has("hitch"), "its JSON parses, with the hitch's summary")
	if json is Dictionary and json["summary"].has("hitch"):
		var summary: Dictionary = json["summary"]["hitch"]
		checks.expect_eq(summary["top_scopes"][0]["name"], String(SPIKE_SCOPE), "its summary names the top scope")
		checks.expect_eq(summary["scene_path"], HITCH_SCENE, "its summary names the scene")
		checks.expect_eq(json["frames"].size(), hitch.get_frame_count(), "it holds every frame of the hitch")
	var trace_text := FileAccess.get_file_as_string(FOLDER.path_join(name + ".trace.json"))
	var trace: Variant = JSON.parse_string(trace_text)
	checks.expect(trace is Dictionary and trace["traceEvents"] is Array, "its trace parses")
	if trace is Dictionary:
		_check_trace_events(checks, trace["traceEvents"], [String(SPIKE_SCOPE)])
	if not hitch_trace_out.is_empty():
		var copy := FileAccess.open(hitch_trace_out, FileAccess.WRITE)
		checks.expect(copy != null, "the hitch's trace is copied to %s" % hitch_trace_out)
		if copy != null:
			copy.store_string(trace_text)
			copy.close()
	for extension in [".csv", ".json", ".trace.json"]:
		DirAccess.remove_absolute(FOLDER.path_join(name + extension))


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
	GubbinsScope.begin_for(&"check.off", capture)
	GubbinsScope.elements(1)
	GubbinsScope.end_with(1)
	await Checks.frames(tree, 3)
	checks.expect(not GubbinsScope.is_recording(), "scopes never record while Capture is off")
	checks.expect(GubbinsScope.get_names().is_empty(), "no name is interned")
	checks.expect(GubbinsScope.get_faults().is_empty(), "there is no recording to fault")
	checks.expect_eq(capture.get_frame_count(), 0, "a capture that never started holds no frame")
	checks.expect(GubbinsCaptureWriter.new().write(capture).is_empty(), "nothing is written")
	checks.expect(not GubbinsFigures.has("scope.check.off"), "no scope figure resolves")
	checks.expect_eq(GubbinsFigures.get_missing_module("scope.check.off"), "capture",
			"a scope figure is left out quietly, its module named")
	var overlay := _overlay_of(PackedStringArray(["fps", "hitches"]))
	tree.root.add_child(overlay)
	await Checks.frames(tree, 3)
	checks.expect(not GubbinsHitchRecorder.get_shared().is_held(), "an open overlay holds no hitch recorder")
	checks.expect(GubbinsHitchRecorder.get_shared().get_hitches().is_empty(), "no hitch is kept")
	checks.expect(not GubbinsScope.is_recording(), "an open overlay records no scope")
	checks.expect_eq(GubbinsFigures.get_missing_module("hitches"), "capture",
			"the hitches figure is left out quietly, its module named")
	_free_board(overlay)
	checks.expect_eq(probes.is_sampler_on(), sampler_before, "nothing holds the sampler for it")
	checks.expect_eq(Checks.frame_connections(tree), connections, "nothing connects to a frame signal for it")
