## The script that runs a benchmark (addons/gubbins/benchmark/run.gd), started as a user starts it. The regressions it
## catches: an exit code that does not say what the limits came to, or a script that ends well where it could not run; a
## run's process that is not started, not waited for or not read; a limit of a condition left out that spoils the rest; a
## loss that the default count of rounds cannot show; work that did not start and is measured; a condition whose options
## never reach the starter; a run that fails and leaves its reason nowhere; a script error in a measured frame that passes, or that
## stops the script before each condition has a run; a fixed step called held; an engine that never ends; and a report, a
## baseline or a table that is not written. The heavy condition works 3 ms a frame and the light one 0.2, so no verdict
## here hangs on a machine's speed.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const SCRIPT := "res://addons/gubbins/benchmark/run.gd"
const SUMS := "--benchmark=res://benchmarks/sums.tres"
const OVER := "--benchmark=res://tests/benchmark_over.tres"
const NO_ANSWER := "--benchmark=res://tests/benchmark_no_answer.tres"
const TOO_LONG := "--benchmark=res://tests/benchmark_too_long.tres"
const SingleRun := preload("res://addons/gubbins/benchmark/single_run.gd")
const ERRORS := "--benchmark=res://tests/benchmark_errors.tres"
const ERRORS_REPORT := "user://gubbins/checks/errors.json"
const REPORT := "user://gubbins/checks/sums.json"
const LIGHT_REPORT := "user://gubbins/checks/sums_light.json"
## Far longer than the longest script takes (30 rounds of 2 conditions): a script past it hangs.
const LIMIT_SECONDS := 900
const TABLE := "user://gubbins/checks/sums.md"


func run(checks: Checks, tree: SceneTree) -> void:
	# Each mode that switches a module off is checked by its own group; these runs take longest, and prove nothing there.
	for argument in OS.get_cmdline_user_args():
		if argument.ends_with("-off") or argument == "--expect-stale":
			return
	# One after the other: a run keeps a second engine busy already, so more at once would load the machine.
	await _expect_code(checks, tree, [], 3, "with no benchmark it could not run")
	await _expect_code(checks, tree, [SUMS, "--rnus=6"], 3, "an argument it does not know is told, not passed over")
	await _expect_code(checks, tree, [SUMS, "--baseline=no such baseline"], 3, "nor is a baseline that is not there")
	var failed := await _expect_code(checks, tree, [NO_ANSWER, "--runs=1"], 3,
			"a starter that does not end as it should is no run")
	await _expect_code(checks, tree, [TOO_LONG, "--condition=default", "--single-run=user://gubbins/checks/too_long.json"], SingleRun.EXIT_TOO_LONG,
			"a run past its time ends itself, before the script ends it by force")
	var too_long := await _expect_code(checks, tree, [TOO_LONG, "--runs=1"], 3, "and the script has no result of it")
	var too_long_log := "user://gubbins/benchmark/runs/%d.log" % too_long
	checks.expect(FileAccess.get_file_as_string(too_long_log).contains("the run ends itself"),
			"because it ended itself there too")
	DirAccess.remove_absolute(too_long_log)
	await _expect_code(checks, tree, [OVER, "--runs=6", "--conditions=heavy"], 1, "a limit that is passed fails")
	var failed_log := "user://gubbins/benchmark/runs/%d.log" % failed
	checks.expect(FileAccess.get_file_as_string(failed_log).contains("did not return a Dictionary"),
			"the log of a failed run says why")
	DirAccess.remove_absolute(failed_log)
	await _expect_code(checks, tree, [ERRORS, "--runs=6", "--report=" + ERRORS_REPORT, "--save-baseline=errors",
			"--base=well"], 2,
			"a script error in the measured frames leaves no verdict")
	var spoilt := GubbinsBenchmarkReport.load(ERRORS_REPORT)
	checks.expect(spoilt != null and spoilt.get_run_count("broken") == 1 and spoilt.get_run_count("well") == 1,
			"and ends the rounds when each condition has its run")
	var told := spoilt.get_messages("broken") if spoilt != null else []
	checks.expect(told.size() == 2 and told.all(func(message: Dictionary) -> bool:
			return message["kind"] == "script error" and message["file"] == "res://tests/benchmark_errors.gd"),
			"the report has each error (%s)" % [told])
	if spoilt != null and told.size() == 2:
		var figures: Dictionary = spoilt.to_dictionary()["runs"][0]["figures"]
		for message: Dictionary in told:
			var calls: Array = figures["scope.bad%s.calls" % message["function"]]["samples"]
			checks.expect_eq(message["frame"], calls.find(1.0) + 1.0, "with the frame that had it (%s, %s)" % [message, calls])
		checks.expect_eq(figures["frame"]["reason"], null, "a fixed step holds no frame back")
	checks.expect(not GubbinsBenchmarkReport.get_baselines().has("errors"), "and it is no baseline")
	DirAccess.remove_absolute(ERRORS_REPORT)
	DirAccess.remove_absolute(ERRORS_REPORT.get_basename() + ".conditions.json")
	await _expect_code(checks, tree, [SUMS, "--runs=6", "--conditions=light", "--report=" + LIGHT_REPORT], 0,
			"limits that hold pass, without the condition left out")
	await _expect_code(checks, tree, [SUMS, "--report=" + REPORT, "--markdown=" + TABLE, "--base=light", "--gate"], 1,
			"a condition that costs more fails the gate among every figure, by the default rounds")
	var report := GubbinsBenchmarkReport.load(REPORT)
	checks.expect(report != null, "the report is written")
	if report != null:
		checks.expect(report.get_run_count("light") > 9, "so many figures have more rounds than 9 (%d)"
				% report.get_run_count("light"))
		checks.expect_eq(report.get_run_count("heavy"), report.get_run_count("light"), "each condition has its runs")
	var compared: Variant = JSON.parse_string(FileAccess.get_file_as_string(REPORT.get_basename() + ".conditions.json"))
	checks.expect(compared is Dictionary and compared["comparisons"][0]["changes"].any(func(change: Dictionary) -> bool:
			return change["figure"] == "scope.sums" and change["verdict"] == "higher"),
			"the heavy condition costs more than the light one")
	checks.expect(FileAccess.get_file_as_string(TABLE).contains("scope.sums"), "the table is written")
	for path: String in [LIGHT_REPORT, REPORT, REPORT.get_basename() + ".conditions.json", TABLE]:
		DirAccess.remove_absolute(path)


## Runs the script with `arguments`, checks that it ends with `code`, which shows `what`, and answers its process id.
func _expect_code(checks: Checks, tree: SceneTree, arguments: PackedStringArray, code: int, what: String) -> int:
	var process := GubbinsChildEngine.start(ProjectSettings.globalize_path("res://"), SCRIPT, arguments)
	if not await Checks.child_ended(tree, process, LIMIT_SECONDS):
		checks.fail("%s: the script did not end in %d seconds" % [what, LIMIT_SECONDS])
		return process
	checks.expect_eq(OS.get_process_exit_code(process), code, what)
	return process
