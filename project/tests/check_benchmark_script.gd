## The script that runs a benchmark (addons/gubbins/benchmark/run.gd), started as a user starts it. The regressions it
## catches: an exit code that does not say what the limits came to, or a script that ends well where it could not run; a
## run's process that is not started, not waited for or not read; a limit of a condition left out that spoils the rest; a
## loss that the default count of rounds cannot show; work that did not start and is measured; a condition whose options
## never reach the starter; a run that fails and leaves its reason nowhere; and a report, a baseline or a table that is not
## written. The heavy condition works 3 ms a frame and the light one 0.2, so no verdict here hangs on a machine's speed.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const SCRIPT := "res://addons/gubbins/benchmark/run.gd"
const SUMS := "--benchmark=res://benchmarks/sums.tres"
const OVER := "--benchmark=res://tests/benchmark_over.tres"
const NO_ANSWER := "--benchmark=res://tests/benchmark_no_answer.tres"
const REPORT := "user://gubbins/checks/sums.json"
const LIGHT_REPORT := "user://gubbins/checks/sums_light.json"
const TABLE := "user://gubbins/checks/sums.md"


func run(checks: Checks, tree: SceneTree) -> void:
	# Each mode that switches a module off is checked by its own group; these runs take longest, and prove nothing there.
	for argument in OS.get_cmdline_user_args():
		if argument.ends_with("-off") or argument == "--expect-stale":
			return
	# Side by side: each has files of its own, and no verdict here hangs on a machine's speed.
	var started: Array[Array] = [
		[_start([]), 3, "with no benchmark it could not run"],
		[_start([SUMS, "--rnus=6"]), 3, "an argument it does not know is told, not passed over"],
		[_start([SUMS, "--baseline=no such baseline"]), 3, "nor is a baseline that is not there"],
		[_start([NO_ANSWER, "--runs=1"]), 3, "a starter that does not end as it should is no run"],
		[_start([OVER, "--runs=6", "--conditions=heavy"]), 1, "a limit that is passed fails"],
	]
	await _expect_codes(checks, tree, started)
	var failed_log := "user://gubbins/benchmark/runs/%d.log" % started[3][0]
	checks.expect(FileAccess.get_file_as_string(failed_log).contains("did not return a Dictionary"),
			"the log of a failed run says why")
	DirAccess.remove_absolute(failed_log)
	started = [
		[_start([SUMS, "--runs=6", "--conditions=light", "--report=" + LIGHT_REPORT]), 0,
				"limits that hold pass, without the condition left out"],
		[_start([SUMS, "--report=" + REPORT, "--markdown=" + TABLE, "--base=light", "--gate"]), 1,
				"a condition that costs more fails the gate among every figure, by the default rounds"],
	]
	await _expect_codes(checks, tree, started)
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


## Starts the script with `arguments` and answers its process.
func _start(arguments: PackedStringArray) -> int:
	var all: PackedStringArray = ["--headless", "--path", ProjectSettings.globalize_path("res://"), "--script", SCRIPT, "--"]
	all.append_array(arguments)
	return OS.create_process(OS.get_executable_path(), all)


## Waits for each process of `started` (its id, the exit code expected, what that shows).
func _expect_codes(checks: Checks, tree: SceneTree, started: Array[Array]) -> void:
	for entry in started:
		while OS.is_process_running(entry[0]):
			await tree.create_timer(0.05).timeout
		checks.expect_eq(OS.get_process_exit_code(entry[0]), entry[1], entry[2])
