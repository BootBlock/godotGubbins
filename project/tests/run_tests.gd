## Headless checks of the staged addon. Exit code 0 when every check passes, 1 otherwise.
## Run: godot --headless --path project --script res://tests/run_tests.gd [-- --expect-stale] [-- --redline-off]
## [-- --diagnose-off] [-- --guide-off] [-- --capture-off] [-- --counters-off] [-- --trace-out=<path>]
## [-- --advisor-off] [-- --gpu-passes-off] [-- --benchmark-off] [-- --xr-off] [-- --xr-on]
## [-- --remote-off] [-- --hitch-trace-out=<path>] [-- --update-golden]
## With --expect-stale, the library must report itself stale (CI runs it after corrupting the
## recorded hashes, to prove the check can fail). With --redline-off, Redline must be switched off (CI runs it with an
## override.cfg that turns its module off, to prove a switched-off module does nothing). With --diagnose-off, the same
## for Diagnose, with --guide-off for Guide, with --capture-off for Capture, with --counters-off for Counters, with
## --gpu-passes-off for GPU passes, with --benchmark-off for Benchmark, with --xr-off for XR, with --remote-off for the
## link for agents, and with --advisor-off for the advisor. With --xr-on, the project measures a headset (an override.cfg turns gubbins/xr/enabled and
## xr/openxr/enabled on) and none is there (the engine's own --xr-mode off).
## With --trace-out=<path>, the Chrome trace a capture check writes is also copied to <path>, for tools/trace_check.py,
## and with --hitch-trace-out=<path> the trace of the planted hitch. With --update-golden, the golden prompts
## (tests/prompts/) are written afresh rather than checked, for their diff to be reviewed.
##
## Each check_*.gd file under res://tests/ is a group: a RefCounted with a run(checks, tree) method,
## which may await frames. The groups load only once the library is, since they name its classes.
extends SceneTree

const EXTENSION_PATH := "res://addons/gubbins/gubbins.gdextension"
const GROUPS := [
	"res://tests/check_library.gd",
	"res://tests/check_modules.gd",
	"res://tests/check_scripts.gd",
	"res://tests/check_run_stats.gd",
	"res://tests/check_probes.gd",
	"res://tests/check_machine_memory.gd",
	"res://tests/check_host.gd",
	"res://tests/check_ui_theme.gd",
	"res://tests/check_source.gd",
	"res://tests/check_redline.gd",
	"res://tests/check_bound_by.gd",
	"res://tests/check_diagnose.gd",
	"res://tests/check_census.gd",
	"res://tests/check_idle_hooks.gd",
	"res://tests/check_core_rules.gd",
	"res://tests/check_diagnose_scenes.gd",
	"res://tests/check_guide.gd",
	"res://tests/check_prompts.gd",
	"res://tests/check_findings_view.gd",
	"res://tests/check_broken.gd",
	"res://tests/check_capture.gd",
	"res://tests/check_counters.gd",
	"res://tests/check_gpu_passes.gd",
	"res://tests/check_benchmark.gd",
	"res://tests/check_benchmark_script.gd",
	"res://tests/check_read_types.gd",
	"res://tests/check_xr.gd",
	"res://tests/check_advisor.gd",
	"res://tests/check_advisor_scenes.gd",
	"res://tests/check_remote.gd",
]

const Checks := preload("res://tests/checks.gd")


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var checks := Checks.new()
	if not GDExtensionManager.is_extension_loaded(EXTENSION_PATH):
		checks.fail("%s is not loaded" % EXTENSION_PATH)
	else:
		for path: String in GROUPS:
			var group: Script = load(path)
			if group == null or not group.can_instantiate():
				checks.fail("%s did not load" % path)
				continue
			checks.group = path.get_file().get_basename()
			await group.new().run(checks, self)
	for left_out in checks.not_run:
		print("NOT RUN: ", left_out)
	for failure in checks.failures:
		printerr("FAIL: ", failure)
	print("%d check(s) failed." % checks.failures.size() if not checks.failures.is_empty() else
			"All %d checks passed." % checks.passed)
	quit(1 if not checks.failures.is_empty() else 0)
