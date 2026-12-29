## Headless checks of the staged addon. Exit code 0 when every check passes, 1 otherwise.
## Run: godot --headless --path project --script res://tests/run_tests.gd [-- --expect-stale] [-- --redline-off]
## [-- --diagnose-off] [-- --guide-off] [-- --capture-off] [-- --counters-off] [-- --trace-out=<path>]
## [-- --advisor-off] [-- --gpu-passes-off] [-- --benchmark-off] [-- --xr-off] [-- --xr-on]
## [-- --remote-off] [-- --hitch-trace-out=<path>] [-- --update-golden] [-- --only=<group>,<group>]
## With --only, only these groups run, each by its name, such as check_docs. Several runs then share the work.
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
	"res://tests/check_docs.gd",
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
	"res://tests/check_warn.gd",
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


## Hears a script error in a check. The engine then leaves the function, so all checks below that line would be missing
## without a word.
class BrokenChecks extends Logger:
	var _lock := Mutex.new()
	var _found := PackedStringArray()

	func _log_error(_function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int,
			_script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_SCRIPT and file.begins_with("res://tests/check"):
			_lock.lock()
			_found.append("%s:%d stopped: %s" % [file, line, rationale if not rationale.is_empty() else code])
			_lock.unlock()

	func take() -> PackedStringArray:
		_lock.lock()
		var found := _found
		_found = PackedStringArray()
		_lock.unlock()
		return found


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var checks := Checks.new()
	var broken := BrokenChecks.new()
	OS.add_logger(broken)
	if not GDExtensionManager.is_extension_loaded(EXTENSION_PATH):
		checks.fail("%s is not loaded" % EXTENSION_PATH)
	else:
		for path in _groups(checks):
			var group: Script = load(path)
			if group == null or not group.can_instantiate():
				checks.fail("%s did not load" % path)
				continue
			checks.group = path.get_file().get_basename()
			var began := Time.get_ticks_msec()
			await group.new().run(checks, self)
			for fault in broken.take():
				checks.fail(fault)
			print("%s: %.1f s" % [checks.group, (Time.get_ticks_msec() - began) / 1000.0])
	OS.remove_logger(broken)
	for left_out in checks.not_run:
		print("NOT RUN: ", left_out)
	for failure in checks.failures:
		printerr("FAIL: ", failure)
	print("%d check(s) failed." % checks.failures.size() if not checks.failures.is_empty() else
			"All %d checks passed." % checks.passed)
	quit(1 if not checks.failures.is_empty() else 0)


## The paths of the groups to run: all, or those that --only names. A name that no group has is a failure.
func _groups(checks: Checks) -> PackedStringArray:
	var all := PackedStringArray(GROUPS)
	for argument in OS.get_cmdline_user_args():
		if not argument.begins_with("--only="):
			continue
		var chosen := PackedStringArray()
		for group in argument.trim_prefix("--only=").split(","):
			var path := "res://tests/%s.gd" % group
			if all.has(path):
				chosen.append(path)
			else:
				checks.fail("there is no group %s" % group)
		return chosen
	return all
