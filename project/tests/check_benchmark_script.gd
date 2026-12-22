## The script that runs a benchmark (addons/gubbins/benchmark/run.gd), started as a user starts it. The regressions it
## catches: an exit code that does not say what the limits came to, or a script that ends well where it could not run; a
## run's process that is not started, not waited for or not read; a condition whose options never reach the starter; and a
## report, a baseline or a table that is not written. The heavy condition works 3 ms a frame and the light one 0.2, so no
## verdict here hangs on a machine's speed.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const SCRIPT := "res://addons/gubbins/benchmark/run.gd"
const SUMS := "--benchmark=res://benchmarks/sums.tres"
const OVER := "--benchmark=res://tests/benchmark_over.tres"
const REPORT := "user://gubbins/checks/sums.json"
const TABLE := "user://gubbins/checks/sums.md"


func run(checks: Checks, _tree: SceneTree) -> void:
	# Each mode that switches a module off is checked by its own group; these runs take longest, and prove nothing there.
	for argument in OS.get_cmdline_user_args():
		if argument.ends_with("-off") or argument == "--expect-stale":
			return
	checks.expect_eq(_start([]), 3, "with no benchmark it could not run")
	checks.expect_eq(_start([SUMS, "--rnus=6"]), 3, "an argument it does not know is told, not passed over")
	checks.expect_eq(_start([SUMS, "--baseline=no such baseline"]), 3, "nor is a baseline that is not there")
	checks.expect_eq(_start([SUMS, "--runs=1", "--conditions=light"]), 2, "one run is no result")
	checks.expect_eq(_start([OVER, "--runs=6", "--conditions=heavy"]), 1, "a limit that is passed fails")

	checks.expect_eq(_start([SUMS, "--runs=6", "--report=" + REPORT, "--markdown=" + TABLE, "--base=light",
			"--figures=scope.sums"]), 0, "limits that hold pass")
	var report := GubbinsBenchmarkReport.load(REPORT)
	checks.expect(report != null, "the report is written")
	if report != null:
		checks.expect_eq([report.get_run_count("light"), report.get_run_count("heavy")], [6, 6],
				"each condition has its runs")
	var compared: Variant = JSON.parse_string(FileAccess.get_file_as_string(REPORT.get_basename() + ".conditions.json"))
	checks.expect(compared is Dictionary and compared["comparisons"][0]["changes"][0]["verdict"] == "higher",
			"the heavy condition costs more than the light one")
	checks.expect(FileAccess.get_file_as_string(TABLE).contains("scope.sums"), "the table is written")
	for path: String in [REPORT, REPORT.get_basename() + ".conditions.json", TABLE]:
		DirAccess.remove_absolute(path)


## Runs the script with `arguments` and answers its exit code.
func _start(arguments: PackedStringArray) -> int:
	var all: PackedStringArray = ["--headless", "--path", ProjectSettings.globalize_path("res://"), "--script", SCRIPT, "--"]
	all.append_array(arguments)
	var output: Array = []
	var code := OS.execute(OS.get_executable_path(), all, output, true)
	print("benchmark script %s: exit code %d" % [arguments, code])
	return code
