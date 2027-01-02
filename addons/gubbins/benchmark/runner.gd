## Runs every condition of a benchmark for a number of rounds, each run in a process of its own, then judges the limits,
## compares with a baseline or a base condition, writes what was asked for and answers the exit code. `run.gd` calls it.
extends RefCounted

const EXIT_PASS := 0
const EXIT_FAIL := 1
const EXIT_NO_RESULT := 2
const EXIT_NOT_RUN := 3
const SingleRun := preload("res://addons/gubbins/benchmark/single_run.gd")
const RUN_SCRIPT := "res://addons/gubbins/benchmark/run.gd"
const RUNS_FOLDER := "user://gubbins/benchmark/runs"
const REPORTS_FOLDER := "user://gubbins/benchmark"
const KNOWN_ARGUMENTS := ["benchmark", "runs", "conditions", "windowed-runs", "show-windows", "commit", "report", "markdown",
		"save-baseline", "baseline", "allow", "base", "figures", "gate"]
const DEFAULT_RUNS := 9
const MAX_RUNS := 30
## The frames that the hitch recorder must see before it judges one.
const HITCH_WARM_UP := 120
const SECONDS_BETWEEN_LOOKS := 0.1
## How long after its time limit a run may take to end itself. Only one that hangs then is ended by force.
const SECONDS_TO_END := 20.0

var _tree: SceneTree
var _benchmark: GubbinsBenchmark
var _windowed := false
var _shown := false


func run(tree: SceneTree, arguments: Dictionary) -> int:
	_tree = tree
	for name: String in arguments:
		if not KNOWN_ARGUMENTS.has(name):
			return _fail("there is no argument --%s" % name)
	if not GubbinsModules.is_enabled("benchmark"):
		return _fail("the benchmark module is off (gubbins/modules/benchmark/enabled)")
	var path: String = arguments.get("benchmark", "")
	if not ResourceLoader.exists(path):
		return _fail("--benchmark names no resource (%s)" % path)
	_benchmark = load(path) as GubbinsBenchmark
	if _benchmark == null:
		return _fail("%s is not a GubbinsBenchmark" % path)
	var problems := _benchmark.get_problems()
	if not problems.is_empty():
		return _fail(" ".join(problems))
	var runs_text: String = arguments.get("runs", str(DEFAULT_RUNS))
	var runs := int(runs_text)
	if not runs_text.is_valid_int() or runs < 1 or runs > MAX_RUNS:
		return _fail("--runs is 1 to %d" % MAX_RUNS)
	var conditions := _list(arguments.get("conditions", ""))
	if conditions.is_empty():
		conditions = _benchmark.get_condition_ids()
	for condition in conditions:
		if not _benchmark.get_condition_ids().has(condition):
			return _fail("the benchmark has no condition %s" % condition)
	# Found before the runs, which take minutes.
	var baseline: GubbinsBenchmarkReport = null
	if arguments.has("baseline"):
		baseline = GubbinsBenchmarkReport.load_baseline(arguments["baseline"])
		if baseline == null and arguments["baseline"] in GubbinsBenchmarkReport.get_baselines():
			return _fail("the baseline %s cannot be used, for the reason above" % arguments["baseline"])
		if baseline == null:
			return _fail("there is no baseline %s. The baselines: %s" % [arguments["baseline"],
					", ".join(GubbinsBenchmarkReport.get_baselines())])
	if arguments.has("save-baseline") and GubbinsBenchmarkReport.get_baseline_path(arguments["save-baseline"]).is_empty():
		return _fail("--save-baseline needs a name that a file can have")
	if arguments.has("base") and not conditions.has(arguments["base"]):
		return _fail("--base names no condition of this run")
	if arguments.has("gate") and baseline == null and not arguments.has("base"):
		return _fail("--gate needs --baseline or --base")
	_shown = arguments.has("show-windows")
	_windowed = _shown or arguments.has("windowed-runs") or DisplayServer.get_name() != "headless"
	if DisplayServer.get_name() != "headless":
		# This process only waits, and must not take the graphics card from the runs.
		OS.low_processor_usage_mode = true
		DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_MINIMIZED)

	if _benchmark.warm_up < HITCH_WARM_UP:
		print("benchmark: no hitches are counted, because warm_up is %d frames. They need %d" % [_benchmark.warm_up, HITCH_WARM_UP])
	var report := GubbinsBenchmarkReport.make(_benchmark, conditions)
	report.commit = arguments.get("commit", "")
	if not await _run_rounds(report, path, conditions, runs, arguments):
		return EXIT_NOT_RUN
	return _conclude(report, baseline, arguments)


## Runs the rounds, the conditions in a turned order each round, so that none always runs first. Without --runs, conditions
## that are compared get the rounds that the count of their figures needs, which only a round can tell.
func _run_rounds(report: GubbinsBenchmarkReport, path: String, conditions: PackedStringArray, runs: int,
		arguments: Dictionary) -> bool:
	DirAccess.make_dir_recursive_absolute(RUNS_FOLDER)
	var round_index := 0
	while round_index < runs:
		for turn in conditions.size():
			var condition := conditions[(turn + round_index) % conditions.size()]
			print("benchmark: round %d of %d, %s" % [round_index + 1, runs, condition])
			var measured := await _run_once(path, condition)
			if measured.is_empty() or not report.add_run(measured, round_index + 1):
				_fail("the run of %s in round %d failed%s" % [condition, round_index + 1, _log_note()])
				return false
		round_index += 1
		# No further round can give such a condition a verdict. The round itself ends, so that each condition has a run.
		var failed := Array(conditions).filter(report.has_failed_work)
		if not failed.is_empty():
			printerr("benchmark: an error stopped a part of the work of %s, so the rounds end here" % ", ".join(failed))
			return true
		if arguments.has("base") and conditions.size() > 1:
			var needed := GubbinsBenchmarkComparison.of_conditions(report, arguments["base"],
					_list(arguments.get("figures", ""))).get_rounds_needed()
			if needed > runs and not arguments.has("runs"):
				print("benchmark: %d rounds, which this many figures need" % needed)
				runs = needed
			elif needed > runs and round_index == 1:
				print("benchmark: this many figures need %d rounds to show a change. Name fewer with --figures, or raise --runs"
						% needed)
	return true


## Runs `condition` in a process of its own and answers what it measured, empty where it failed.
func _run_once(path: String, condition: String) -> Dictionary:
	var out := _run_file("json")
	for path_left: String in [out, _run_file("log")]:
		if FileAccess.file_exists(path_left):
			DirAccess.remove_absolute(path_left)
	var process := GubbinsChildEngine.start(ProjectSettings.globalize_path("res://"), RUN_SCRIPT,
			["--single-run=" + out, "--benchmark=" + path, "--condition=" + condition], _engine_arguments(condition),
			_windowed, _shown)
	if process <= 0:
		_fail("the engine did not start")
		return {}
	var limit_msec := Time.get_ticks_msec() + int((_benchmark.time_limit_s + SECONDS_TO_END) * 1000.0)
	while GubbinsChildEngine.is_running(process):
		if Time.get_ticks_msec() > limit_msec:
			GubbinsChildEngine.stop(process)
			return _took_too_long()
		await _tree.create_timer(SECONDS_BETWEEN_LOOKS).timeout
	if GubbinsChildEngine.get_exit_code(process) == SingleRun.EXIT_TOO_LONG:
		return _took_too_long()
	if GubbinsChildEngine.get_exit_code(process) != 0 or not FileAccess.file_exists(out):
		return {}
	var measured: Variant = JSON.parse_string(FileAccess.get_file_as_string(out))
	DirAccess.remove_absolute(out)
	if measured is not Dictionary:
		return {}
	DirAccess.remove_absolute(_run_file("log"))
	return measured


func _took_too_long() -> Dictionary:
	_fail("the run took more than time_limit_s, %s seconds" % _benchmark.time_limit_s)
	return {}


## The file of this process's present run, which another benchmark at the same time does not share.
func _run_file(extension: String) -> String:
	return RUNS_FOLDER.path_join("%d.%s" % [OS.get_process_id(), extension])


## Where the errors of a failed run are. A run's own output does not reach a pipe on Windows, so a build server has only
## this.
func _log_note() -> String:
	var path := _run_file("log")
	return ". Its errors are in " + ProjectSettings.globalize_path(path) if FileAccess.file_exists(path) else ""


func _engine_arguments(condition: String) -> PackedStringArray:
	var arguments: PackedStringArray = ["--quiet", "--log-file", ProjectSettings.globalize_path(_run_file("log"))]
	if _benchmark.fixed_fps > 0:
		arguments.append_array(["--fixed-fps", str(_benchmark.fixed_fps)])
	if _benchmark.renderer_passes:
		arguments.append("--gpu-profile")
	var found := _benchmark.find_condition(condition)
	if found != null:
		arguments.append_array(found.engine_arguments)
	return arguments


## Writes the report and the comparisons, prints them, and answers the exit code.
func _conclude(report: GubbinsBenchmarkReport, baseline: GubbinsBenchmarkReport, arguments: Dictionary) -> int:
	var figures := _list(arguments.get("figures", ""))
	var comparisons: Dictionary[String, GubbinsBenchmarkComparison] = {}
	if baseline != null:
		comparisons["baseline"] = GubbinsBenchmarkComparison.with_baseline(baseline, report,
				_list(arguments.get("allow", "")), figures)
	if arguments.has("base"):
		comparisons["conditions"] = GubbinsBenchmarkComparison.of_conditions(report, arguments["base"], figures)
	var report_path: String = arguments.get("report", REPORTS_FOLDER.path_join(_benchmark.id + ".json"))
	var written := report.save(report_path) == OK
	var markdown := report.to_markdown()
	var codes: Array[int] = [report.get_exit_code()]
	for name: String in comparisons:
		var comparison := comparisons[name]
		written = comparison.save("%s.%s.json" % [report_path.get_basename(), name]) == OK and written
		markdown += "\n" + comparison.to_markdown()
		if arguments.has("gate"):
			codes.append(comparison.get_exit_code())
	print(markdown)
	if arguments.has("markdown"):
		written = _write(arguments["markdown"], markdown) and written
	if arguments.has("save-baseline") and not _has_failed_work(report):
		written = report.save_baseline(arguments["save-baseline"]) == OK and written
	if not written:
		return _fail("a file could not be written")
	print("benchmark: the report is in ", ProjectSettings.globalize_path(report_path))
	# A failure is certain, so it beats a missing result.
	for code: int in [EXIT_FAIL, EXIT_NO_RESULT]:
		if codes.has(code):
			return code
	return EXIT_PASS


## Whether a run had an error that stopped a part of its work, said where the report was to be a baseline.
func _has_failed_work(report: GubbinsBenchmarkReport) -> bool:
	for condition in report.get_condition_ids():
		if report.has_failed_work(condition):
			printerr("benchmark: the baseline is not saved, because an error stopped a part of the work of ", condition)
			return true
	return false


func _write(path: String, text: String) -> bool:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var file := FileAccess.open(path, FileAccess.WRITE)
	return file != null and file.store_string(text)


func _list(text: String) -> PackedStringArray:
	return text.split(",", false)


func _fail(message: String) -> int:
	printerr("benchmark: ", message, ".")
	return EXIT_NOT_RUN
