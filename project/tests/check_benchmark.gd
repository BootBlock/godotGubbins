## Benchmark: runs, limits, baselines and the report of a change. The regressions each check catches: a class or a method
## not registered; a run that leaves out a frame, a scope or a host's value, that never finishes, or that leaves a probe
## held behind it; a GPU figure that reads 0 where there is no GPU; a limit that passes with nothing measured, or on too
## few runs, or one of a condition left out; a scope that a run did not need read as unknown; a source of the game's that is
## never polled; spans lost in the warm-up that spoil the run; runs of other settings judged together; a baseline that holds every sample, or is compared although the
## game ran under other conditions; a change told with the wrong sign, or one told where nothing changed; and a report
## that a file does not give back.
## Run with `-- --benchmark-off` (and `gubbins/modules/benchmark/enabled=false` in override.cfg) to check the
## switched-off module instead. The figures here are given by hand: no check reads a real time.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const METHODS := {
	"GubbinsBenchmark": ["get_condition_ids", "find_condition", "get_problems"],
	"GubbinsBenchmarkRun": ["listen", "record", "stop", "is_recording", "add_sample"],
	"GubbinsBenchmarkReport": ["make", "load", "load_baseline", "get_baselines", "add_run", "get_limits", "get_messages", "has_failed_work", "get_verdict",
			"get_exit_code", "to_json", "to_markdown", "save", "save_baseline"],
	"GubbinsBenchmarkComparison": ["with_baseline", "of_conditions", "get_comparisons", "get_exit_code", "to_markdown"],
}
const FOLDER := "user://gubbins/checks/benchmark"
const BASELINES_SETTING := "gubbins/benchmark/baselines"
const RUNS := 9
const FRAMES := 5
const WARM_UP := 2
## The frames a run may take to finish.
const FRAMES_TO_FINISH := 60
## More spans than a thread's ring has room for (16384).
const TOO_MANY_SPANS := 20_000


## Rows of a game's own, sampled every frame.
class CountedSource extends GubbinsSource:
	func _get_rows() -> Array[GubbinsRowSpec]:
		var row := GubbinsRowSpec.new()
		row.id = &"polls"
		row.unit = GubbinsRowSpec.UNIT_COUNT
		return [row]

	func _get_rate_hz() -> float:
		return 1000.0

	func _sample(_now_usec: int) -> PackedFloat64Array:
		return PackedFloat64Array([3.0])


func run(checks: Checks, tree: SceneTree) -> void:
	for type: String in METHODS:
		checks.expect(ClassDB.class_exists(type), "%s is registered" % type)
		for method: String in METHODS[type]:
			checks.expect(ClassDB.class_has_method(type, method), "%s.%s is bound" % [type, method])
	checks.expect(ProjectSettings.has_setting(BASELINES_SETTING), "the baselines' folder has its setting")
	if OS.get_cmdline_user_args().has("--benchmark-off"):
		checks.expect(not GubbinsModules.is_enabled("benchmark"), "Benchmark is switched off")
		checks.expect(not GubbinsBenchmarkRun.new().record(_benchmark(), "a"), "a run does not start")
		return
	checks.expect(GubbinsModules.is_enabled("benchmark"), "Benchmark runs by default")
	_check_problems(checks)
	var measured := await _check_run(checks, tree)
	if measured.is_empty():
		return
	await _check_stopped(checks, tree)
	_check_limits(checks, measured)
	_check_absent_scope(checks, measured)
	_check_runs_differ(checks, measured)
	_check_scene_path(checks)
	_check_baseline(checks, measured)
	_check_redacted(checks, measured)
	_check_messages(checks, measured)
	_check_paced(checks, measured)
	_check_conditions(checks, measured)


static func _benchmark() -> GubbinsBenchmark:
	var benchmark := GubbinsBenchmark.new()
	benchmark.id = "by_hand"
	benchmark.frames = FRAMES
	benchmark.warm_up = WARM_UP
	benchmark.figures = PackedStringArray(["nodes", "no_such_figure"])
	var conditions: Array[GubbinsBenchmarkCondition] = []
	for id: String in ["a", "b"]:
		var condition := GubbinsBenchmarkCondition.new()
		condition.id = id
		condition.options = {"level": 2}
		conditions.append(condition)
	benchmark.conditions = conditions
	return benchmark


static func _limit(figure: String, maximum: float, conditions: PackedStringArray) -> GubbinsBenchmarkLimit:
	var limit := GubbinsBenchmarkLimit.new()
	limit.figure = figure
	limit.maximum = maximum
	limit.conditions = conditions
	return limit


func _check_problems(checks: Checks) -> void:
	checks.expect_eq(_benchmark().get_problems(), PackedStringArray(), "a sound benchmark has no fault")
	checks.expect_eq(GubbinsBenchmark.new().get_condition_ids(), PackedStringArray(["default"]),
			"a benchmark with no conditions has one")
	var faulty := _benchmark()
	faulty.id = ""
	faulty.frames = 0
	faulty.limits = [_limit("frame", 1.0, ["c"]), _limit("", 1.0, [])] as Array[GubbinsBenchmarkLimit]
	checks.expect_eq(faulty.get_problems().size(), 4, "each fault is told (%s)" % [faulty.get_problems()])
	_check_statistic(checks)


## Godot makes 0 of a word in a number's place, which is the mean, so a limit on the worst frame passed by its mean.
func _check_statistic(checks: Checks) -> void:
	const PATH := "user://gubbins/checks/statistic.tres"
	DirAccess.make_dir_recursive_absolute(PATH.get_base_dir())
	for written: String in ['"worst"', "4", '"worse"', '""', "7", "2.5"]:
		FileAccess.open(PATH, FileAccess.WRITE).store_string('[gd_resource type="GubbinsBenchmarkLimit" format=3]\n\n[resource]\nfigure = "work"\nstatistic = %s\nmaximum = 1.0\n' % written)
		var limit := ResourceLoader.load(PATH, "", ResourceLoader.CACHE_MODE_IGNORE) as GubbinsBenchmarkLimit
		var benchmark := _benchmark()
		benchmark.limits = [limit] as Array[GubbinsBenchmarkLimit]
		var problems := benchmark.get_problems()
		if written in ['"worst"', "4"]:
			checks.expect(limit.statistic == GubbinsBenchmarkLimit.STATISTIC_WORST and problems.is_empty(), "the statistic %s is the worst (%s)" % [written, problems])
		else:
			checks.expect(problems.size() == 1 and problems[0].contains("one of mean, median, p95, p99, worst, low_1, low_01, or 0 to 6"),
					"the statistic %s is refused (%s)" % [written, problems])
	DirAccess.remove_absolute(PATH)


## A run in this process: a scope in every other frame, and a value of the host's a frame.
func _check_run(checks: Checks, tree: SceneTree) -> Dictionary:
	var connections := Checks.frame_connections(tree)
	var recorder := GubbinsBenchmarkRun.new()
	recorder.host_settings = {"quality": "high"}
	var runs: Array[Dictionary] = []
	recorder.finished.connect(func(measured: Dictionary) -> void: runs.append(measured))
	GubbinsFigures.register_source(&"bench", CountedSource.new())
	var benchmark := _benchmark()
	benchmark.figures = PackedStringArray(["nodes", "no_such_figure", "bench/polls", "work", "fps"])
	checks.expect(recorder.record(benchmark, "a"), "a run starts")
	for span in TOO_MANY_SPANS:
		GubbinsScope.begin(&"benchmark.check")
		GubbinsScope.end()
	checks.expect(not recorder.record(_benchmark(), "a"), "and does not start again while it records")
	for frame in FRAMES_TO_FINISH:
		if not runs.is_empty():
			break
		if frame % 2 == 0:
			GubbinsScope.begin(&"benchmark.check")
			GubbinsScope.end()
		recorder.add_sample("score", 7.0, "count", false)
		await tree.process_frame
	GubbinsFigures.unregister_source(&"bench")
	checks.expect_eq(runs.size(), 1, "it finishes once")
	if runs.is_empty():
		return {}
	checks.expect(not recorder.is_recording(), "and records no more")
	checks.expect_eq(Checks.frame_connections(tree), connections, "it leaves nothing connected to the frame")
	var measured := runs[0]
	var figures: Dictionary = measured["figures"]
	checks.expect_eq(measured["frames_measured"], FRAMES, "it measures the frames asked for")
	# With no window, the engine holds each frame to 6.9 ms, whatever the game costs. With one, the vertical sync does.
	var headless := DisplayServer.get_name() == "headless"
	var synced := not headless and DisplayServer.window_get_vsync_mode() != DisplayServer.VSYNC_DISABLED
	var paced := synced or (headless and not OS.get_cmdline_args().has("--fixed-fps"))
	for id: String in ["frame", "fps"]:
		checks.expect_eq(figures[id]["reason"], "paced" if paced else null, "%s has no value where the run is held back" % id)
	for id: String in ["process" if synced else "work", "nodes"]:
		checks.expect(figures.has(id) and figures[id]["samples"].size() == FRAMES and figures[id]["reason"] == null,
				"%s has a sample a frame" % id)
	checks.expect(figures["nodes"]["statistics"]["median"] > 0.0, "a figure of the catalogue is read")
	checks.expect(figures["bench/polls"]["reason"] == null and figures["bench/polls"]["statistics"]["median"] == 3.0,
			"a source of the game's is polled (%s)" % [figures["bench/polls"]])
	checks.expect_eq(figures["no_such_figure"]["reason"], "unknown_figure", "an unknown figure says so")
	checks.expect_eq(figures["hitches"]["reason"], "warm_up_too_short", "hitches are not judged after a short warm-up")
	checks.expect(figures.has("host.score") and figures["host.score"]["statistics"]["median"] == 7.0,
			"the host's values are taken")
	checks.expect(not figures["host.score"]["higher_is_worse"] and not figures["fps"]["higher_is_worse"] and figures["frame"]["higher_is_worse"],
			"each figure says whether higher is worse")
	if GubbinsModules.is_enabled("capture"):
		checks.expect_eq(figures["scope.benchmark.check"]["reason"], null, "spans lost in the warm-up spoil nothing")
		var calls: Array = figures["scope.benchmark.check.calls"]["samples"]
		checks.expect(calls.size() == FRAMES and calls.has(0.0) and calls.has(1.0),
				"a scope that did not run in a frame has 0 there (%s)" % [calls])
	else:
		checks.expect_eq(measured["unmeasured"].get("scope"), "module_off", "the scopes say that Capture is off")
	if RenderingServer.get_rendering_device() == null or not GubbinsModules.is_enabled("gpu_passes"):
		checks.expect(not figures.has("gpu_frame"), "there is no GPU figure without a GPU")
		checks.expect_eq(measured["unmeasured"].get("gpu_pass"), "no_rendering_device" if
				GubbinsModules.is_enabled("gpu_passes") else "module_off", "and the run says why")
	return measured


func _check_stopped(checks: Checks, tree: SceneTree) -> void:
	var recorder := GubbinsBenchmarkRun.new()
	recorder.record(_benchmark(), "a")
	for frame in WARM_UP + 2:
		await tree.process_frame
	recorder.stop()
	var measured: Dictionary = await recorder.finished
	checks.expect_eq(measured["figures"]["frame"]["reason"], "frames_missing", "a run stopped early says what it lacks")
	if GubbinsModules.is_enabled("capture"):
		checks.expect_eq(measured["unmeasured"].get("scope"), "frames_missing", "of a scope it did not meet too")


## `measured` as a run of `condition`, with the median of `frame` and `scope.x` set by hand.
static func _made(measured: Dictionary, condition: String, frame_ms: float, scope_ms: float) -> Dictionary:
	var made := measured.duplicate(true)
	made["condition"] = condition
	made["figures"]["frame"]["reason"] = null
	if not made["figures"]["frame"].has("statistics"):
		made["figures"]["frame"]["statistics"] = made["figures"]["work"]["statistics"].duplicate()
	for statistic: String in made["figures"]["frame"]["statistics"]:
		made["figures"]["frame"]["statistics"][statistic] = frame_ms
	made["figures"]["scope.x"] = {"unit": "ms", "reason": null, "statistics": {"median": scope_ms}, "samples": [scope_ms],
			"higher_is_worse": made.get("higher_is_worse", true)}
	made.erase("higher_is_worse")
	return made


## A report of `RUNS` rounds of both conditions, `b` slower than `a` by `step` in the scope, with a little noise.
static func _report(measured: Dictionary, limits: Array[GubbinsBenchmarkLimit], shift: float, step: float,
		runs: int = RUNS) -> GubbinsBenchmarkReport:
	var benchmark := _benchmark()
	benchmark.limits = limits
	var report := GubbinsBenchmarkReport.make(benchmark)
	for index in runs:
		var noise := 0.01 * ((index * 7) % RUNS)
		report.add_run(_made(measured, "a", 10.0 + noise, 2.0 + shift + noise), index + 1)
		report.add_run(_made(measured, "b", 10.0 + noise, 2.0 + shift + step + noise * 0.9), index + 1)
	return report


func _check_limits(checks: Checks, measured: Dictionary) -> void:
	var passing := _report(measured, [_limit("scope.x", 3.0, []), _limit("frame", 20.0, ["a"])], 0.0, 0.5)
	checks.expect_eq(passing.get_limits().size(), 3, "a limit with no conditions holds for each")
	checks.expect_eq(passing.get_verdict(), "pass", "limits well above the runs pass")
	checks.expect_eq(passing.get_exit_code(), 0, "with exit code 0")
	var free := _report(measured, [], 0.0, 0.5)
	checks.expect(free.get_exit_code() == 0 and free.to_markdown().contains("**: no limits set\n"), "without limits the text claims no pass (%s)" % free.to_markdown())
	var failing := _report(measured, [_limit("scope.x", 2.2, []), _limit("gpu_pass.x", 1.0, [])], 0.0, 0.5)
	checks.expect_eq(failing.get_exit_code(), 1, "one failure beats a missing result")
	var unknown := _report(measured, [_limit("scope.x", 3.0, []), _limit("gpu_pass.x", 1.0, ["a"]),
			_limit("scope.typo", 1.0, ["a"])], 0.0, 0.5)
	checks.expect_eq(unknown.get_exit_code(), 2, "a figure that is not known is no pass")
	var limits := unknown.get_limits()
	checks.expect_eq(limits[2]["reason"], measured["unmeasured"].get("gpu_pass", "not_measured"),
			"an unknown GPU pass gives the reason")
	checks.expect(not String(limits[2]["reason_text"]).is_empty(), "in words too")
	checks.expect_eq(limits[3]["reason"], measured["unmeasured"].get("scope", "not_measured"),
			"a scope that no run has is not measured")
	var few := _report(measured, [_limit("scope.x", 3.0, [])], 0.0, 0.5, 5)
	checks.expect_eq([few.get_exit_code(), few.get_limits()[0]["reason"]], [2, "too_few_runs"], "five runs are too few")
	checks.expect_eq(GubbinsBenchmarkReport.make(_benchmark()).get_exit_code(), 2, "a report with no runs is no pass")
	checks.expect(passing.to_markdown().contains("- `no_such_figure`: No figure has this name."),
			"the text of a report says what was not measured")
	checks.expect(passing.to_markdown().contains("| a | `scope.x` median | 2.0"), "the limits make a table (%s)" %
			passing.to_markdown())


func _check_absent_scope(checks: Checks, measured: Dictionary) -> void:
	var benchmark := _benchmark()
	benchmark.limits = [_limit("scope.x", 3.0, [])] as Array[GubbinsBenchmarkLimit]
	var one := GubbinsBenchmarkReport.make(benchmark, ["a"])
	checks.expect_eq(one.get_limits().size(), 1, "the limits of a condition that is left out are left out")
	if measured["unmeasured"].has("scope"):
		return
	for index in RUNS:
		var made := _made(measured, "a", 10.0, 2.0)
		if index == 0:
			made["figures"].erase("scope.x")
		one.add_run(made, index + 1)
	checks.expect_eq(one.get_verdict(), "pass", "a run that the scope did not run in is one that it cost nothing")


func _check_scene_path(checks: Checks) -> void:
	var id := ResourceUID.create_id()
	ResourceUID.add_id(id, "res://no_such_level.tscn")
	var benchmark := _benchmark()
	benchmark.scene = ResourceUID.id_to_text(id)
	checks.expect_eq(GubbinsBenchmarkReport.make(benchmark).to_dictionary()["benchmark"]["scene"],
			"res://no_such_level.tscn", "a scene is named by its path, as a finding names it")
	ResourceUID.remove_id(id)


## A user whose name is a word of the suite's own keys: the names stay, and what holds the name of the user does not.
func _check_redacted(checks: Checks, measured: Dictionary) -> void:
	var folder: Variant = ProjectSettings.get_setting(BASELINES_SETTING)
	ProjectSettings.set_setting(BASELINES_SETTING, FOLDER)
	var user := OS.get_environment("LOGNAME")
	OS.set_environment("LOGNAME", "max")
	var made := measured.duplicate(true)
	made["host_settings"] = {"profile": "max", "password": "swordfish",
			"db": {"tokens": ["swordfish"]}, "note": "Can't log in, password='abc\nswordfish'"}
	checks.expect_eq(_report(made, [], 0.0, 0.5).save_baseline("redacted"), OK, "a baseline is saved")
	var baseline := GubbinsBenchmarkReport.load_baseline("redacted")
	var path := GubbinsBenchmarkReport.get_baseline_path("redacted")
	var text := FileAccess.get_file_as_string(path)
	checks.expect(text.contains("max_fps"), "a key keeps its name")
	checks.expect(not text.contains("\"max\"") and not text.contains("swordfish"), "the user and the secret are taken out")
	if baseline != null:
		var same := GubbinsBenchmarkComparison.with_baseline(baseline, _report(made, [], 0.0, 0.5))
		checks.expect_eq(same.get_comparisons()[0]["mismatches"], [], "and it compares with a new report")
		made["engine_arguments"] = ["--render-thread", "separate"]
		var other := GubbinsBenchmarkComparison.with_baseline(baseline, _report(made, [], 0.0, 0.5))
		checks.expect_eq(other.get_comparisons()[0]["mismatches"].map(func(found: Dictionary) -> String: return found["key"]),
				["engine_arguments"], "other engine arguments are other conditions")
	if user.is_empty():
		OS.unset_environment("LOGNAME")
	else:
		OS.set_environment("LOGNAME", user)
	DirAccess.remove_absolute(path)
	ProjectSettings.set_setting(BASELINES_SETTING, folder)


## Runs with a warning, then with an error that stopped a script. The words of the game are given by hand.
func _check_messages(checks: Checks, measured: Dictionary) -> void:
	var warned := measured.duplicate(true)
	warned["messages"] = {"work_failed": false, "not_kept": 0, "kept": [_message("warning", "Low on coins", 4)]}
	warned["messages"]["not_kept"] = 2
	var limits := [_limit("scope.x", 3.0, [])] as Array[GubbinsBenchmarkLimit]
	var report := _report(warned, limits, 0.0, 0.5)
	checks.expect_eq(report.get_verdict(), "pass", "a warning takes no verdict")
	var messages := report.get_messages("a")
	checks.expect(messages.size() == 1 and messages[0]["runs"] == RUNS and messages[0]["times"] == 2 * RUNS,
			"the same warning of each run is told once (%s)" % [messages])
	checks.expect(report.to_markdown().contains("warning: Low on coins `res://coin.gd:4 Purse::spend` (%d of %d runs, first in measured frame 3)"
			% [RUNS, RUNS]), "the text names it, with its frame")
	checks.expect(report.to_markdown().contains("%d more messages" % (2 * RUNS)), "and it counts those that no run kept")
	var failed := measured.duplicate(true)
	failed["messages"] = {"work_failed": true, "not_kept": 0, "kept": [_message("warning", "Low on coins", 9),
			_message("script error", "Division by zero", 7)]}
	var broken := _report(failed, limits, 0.0, 0.5)
	checks.expect_eq([broken.get_exit_code(), broken.get_limits()[0]["reason"]], [2, "work_failed"],
			"an error that stopped a script leaves no verdict")
	checks.expect_eq(_report(failed, [], 0.0, 0.5).get_exit_code(), 2, "nor does a report with no limits pass")
	var comparison := GubbinsBenchmarkComparison.with_baseline(report, broken)
	var found: Dictionary = comparison.get_comparisons()[0]
	checks.expect(found["new_messages"].size() == 1 and found["new_messages"][0]["text"] == "Division by zero",
			"a comparison names the new message, not one that only moved (%s)" % [found["new_messages"]])
	checks.expect_eq(found["gone_messages"], [], "and none that went")
	checks.expect_eq(_change(comparison, 0, "scope.x")["reason"], "work_failed", "and it has no result")


## Its function has the name that a native one can have.
static func _message(kind: String, text: String, line: int) -> Dictionary:
	return {"kind": kind, "text": text, "file": "res://coin.gd", "line": line, "function": "Purse::spend", "times": 2, "frame": 3}


## Runs whose frames something held back: the work stands for the frame.
func _check_paced(checks: Checks, measured: Dictionary) -> void:
	var benchmark := _benchmark()
	benchmark.limits = [_limit("frame", 20.0, [])] as Array[GubbinsBenchmarkLimit]
	var report := GubbinsBenchmarkReport.make(benchmark)
	for index in RUNS:
		for condition: String in ["a", "b"]:
			var made := _made(measured, condition, 10.0, 2.0)
			made["figures"]["frame"]["reason"] = "paced"
			report.add_run(made, index + 1)
	checks.expect_eq([report.get_exit_code(), report.get_limits()[0]["reason"]], [2, "paced"], "a pause is no frame time")
	var comparison := GubbinsBenchmarkComparison.of_conditions(report, "a")
	checks.expect_eq(_change(comparison, 0, "frame")["verdict"], "missing", "it is not compared")
	var work: Array = comparison.get_comparisons()[0]["changes"].filter(func(change: Dictionary) -> bool:
			return change["figure"] == "work")
	checks.expect_eq(work.size(), 6, "the work is, by each statistic of a frame")
	# The vertical sync waits in the draw, so the work holds the pause too.
	var synced := GubbinsBenchmarkReport.make(benchmark)
	for index in RUNS:
		for condition: String in ["a", "b"]:
			var made := _made(measured, condition, 10.0, 2.0)
			for id: String in ["frame", "work", "draw"]:
				made["figures"][id]["reason"] = "paced"
			synced.add_run(made, index + 1)
	var by_process: Dictionary = GubbinsBenchmarkComparison.of_conditions(synced, "a").get_comparisons()[0]
	checks.expect_eq(by_process["main_figure"], "process", "where the work waits too, the process step stands for it")
	checks.expect(not by_process["changes"].any(func(change: Dictionary) -> bool: return change["figure"] in ["work", "draw"]),
			"and no pause is compared")


func _check_runs_differ(checks: Checks, measured: Dictionary) -> void:
	var report := _report(measured, [_limit("scope.x", 3.0, ["a"])], 0.0, 0.5)
	var other := _made(measured, "a", 10.0, 2.0)
	other["settings"]["window_width"] = 1.0
	checks.expect(report.add_run(other, RUNS + 1), "a run under other settings is taken")
	checks.expect_eq(report.get_limits()[0]["reason"], "runs_differ", "but the condition then has no result")


func _check_baseline(checks: Checks, measured: Dictionary) -> void:
	var folder: Variant = ProjectSettings.get_setting(BASELINES_SETTING)
	ProjectSettings.set_setting(BASELINES_SETTING, FOLDER)
	var before := _report(measured, [_limit("scope.x", 3.0, [])], 0.0, 0.5)
	before.commit = "0123456789abcdef0123456789abcdef01234567"
	checks.expect_eq(before.save_baseline("before"), OK, "a baseline is saved")
	checks.expect(before.save("user://gubbins/checks/report.json") == OK, "a report is saved")
	var whole := GubbinsBenchmarkReport.load("user://gubbins/checks/report.json")
	checks.expect(whole != null and whole.to_json() == before.to_json(), "a report comes back from its file as it was")
	checks.expect(GubbinsBenchmarkReport.get_baselines().has("before"), "and it is listed")
	checks.expect(GubbinsBenchmarkReport.load_baseline("none") == null, "one that is not there is null")
	var baseline := GubbinsBenchmarkReport.load_baseline("before")
	checks.expect(baseline != null, "it loads")
	if baseline != null:
		checks.expect(not baseline.to_json().contains("samples"), "a baseline has no samples")
		checks.expect_eq(baseline.commit, "0123456789ab", "it names the commit, which the redactor leaves in")
		_check_against(checks, measured, baseline)
		var path := GubbinsBenchmarkReport.get_baseline_path("before")
		var older: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
		older["version"] -= 1
		FileAccess.open(path, FileAccess.WRITE).store_string(JSON.stringify(older))
		checks.expect(GubbinsBenchmarkReport.load_baseline("before") == null, "a baseline that measured in another way is refused")
	DirAccess.remove_absolute(GubbinsBenchmarkReport.get_baseline_path("before"))
	DirAccess.remove_absolute("user://gubbins/checks/report.json")
	ProjectSettings.set_setting(BASELINES_SETTING, folder)


func _check_against(checks: Checks, measured: Dictionary, baseline: GubbinsBenchmarkReport) -> void:
	var same := GubbinsBenchmarkComparison.with_baseline(baseline, _report(measured, [], 0.0, 0.5))
	checks.expect_eq(same.get_comparisons()[0]["mismatches"], [], "the same settings are no mismatch")
	checks.expect_eq(_change(same, 0, "scope.x")["verdict"], "no_change", "the same runs are no change")
	checks.expect(same.to_markdown().contains("| `scope.x` median |"), "a scope is in the table also without a change (%s)" % same.to_markdown())
	checks.expect_eq(_change(same, 0, "no_such_figure")["reason"], "unknown_figure", "an unknown figure has no result")
	var faster := GubbinsBenchmarkComparison.with_baseline(baseline, _report(measured, [], -1.0, 0.5))
	var change := _change(faster, 0, "scope.x")
	checks.expect_eq(change["verdict"], "lower", "a gain is told")
	checks.expect_near(change["estimate"], -1.0, 0.03, "with its size")
	checks.expect(faster.to_markdown().contains("Faster"), "and in the table (%s)" % faster.to_markdown())
	var slower := GubbinsBenchmarkComparison.with_baseline(baseline, _report(measured, [], 1.0, 0.5), [], ["scope.x"])
	checks.expect_eq(slower.get_exit_code(), 1, "a loss fails the gate")
	var rate := measured.duplicate(true)
	rate["higher_is_worse"] = false
	var better := GubbinsBenchmarkComparison.with_baseline(baseline, _report(rate, [], 1.0, 0.5), [], ["scope.x"])
	checks.expect_eq([better.get_exit_code(), better.has_worse(), better.has_higher()], [0, false, true],
			"a figure that is better when it is higher passes the gate")
	checks.expect(better.to_markdown().contains("Higher (better)"), "the table says so (%s)" % better.to_markdown())
	var worse := GubbinsBenchmarkComparison.with_baseline(baseline, _report(rate, [], -1.0, 0.5), [], ["scope.x"])
	checks.expect_eq(worse.get_exit_code(), 1, "and fails it when it is lower")

	var elsewhere := measured.duplicate(true)
	elsewhere["settings"]["window_width"] = 1.0
	var moved := _report(elsewhere, [], -1.0, 0.5)
	var refused := GubbinsBenchmarkComparison.with_baseline(baseline, moved, [], ["scope.x"])
	checks.expect_eq(_change(refused, 0, "scope.x")["reason"], "conditions_differ", "other settings give no result")
	checks.expect_eq(refused.get_comparisons()[0]["mismatches"][0]["key"], "settings.window_width", "and are named")
	checks.expect_eq(refused.get_exit_code(), 2, "with exit code 2")
	var allowed := GubbinsBenchmarkComparison.with_baseline(baseline, moved, ["settings.window_width"], ["scope.x"])
	checks.expect_eq(_change(allowed, 0, "scope.x")["verdict"], "lower", "unless the caller allows it by name")


func _check_conditions(checks: Checks, measured: Dictionary) -> void:
	var report := _report(measured, [], 0.0, 0.5)
	var comparison := GubbinsBenchmarkComparison.of_conditions(report, "a", ["scope.x", "frame"])
	checks.expect_eq(comparison.get_comparisons().size(), 1, "each other condition is compared with the base")
	checks.expect_eq(_change(comparison, 0, "scope.x")["verdict"], "higher", "the heavier condition is told")
	checks.expect_eq(_change(comparison, 0, "frame")["verdict"], "no_change", "and what it did not change")
	var all := GubbinsBenchmarkComparison.of_conditions(_report(measured, [], 0.0, 0.5, 1), "a")
	checks.expect(all.get_rounds_needed() > RUNS, "many figures need more rounds (%d)" % all.get_rounds_needed())
	var few := GubbinsBenchmarkComparison.of_conditions(_report(measured, [], 0.0, 0.5, 1), "a", ["scope.x"])
	checks.expect_eq(few.get_rounds_needed(), 6, "one figure needs the fewest")
	report.add_run(_made(measured, "a", 10.0, 2.0), RUNS + 1)
	var uneven := GubbinsBenchmarkComparison.of_conditions(report, "a", ["scope.x"])
	checks.expect_eq(_change(uneven, 0, "scope.x")["reason"], "rounds_differ", "unlike rounds are not paired")


static func _change(comparison: GubbinsBenchmarkComparison, place: int, figure: String) -> Dictionary:
	for change: Dictionary in comparison.get_comparisons()[place]["changes"]:
		if change["figure"] == figure and change["statistic"] == "median":
			return change
	return {"verdict": "missing", "reason": "missing", "estimate": NAN}
