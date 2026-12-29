## Runs a benchmark (`GubbinsBenchmark`) from the command line and ends with an exit code: 0 where every limit passed, 1
## where one failed, 2 where there is no certain result, 3 where the benchmark could not run.
##
## godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://my_benchmark.tres
##     [--runs=9] [--conditions=<id>,<id>] [--windowed-runs] [--show-windows] [--commit=<text>]
##     [--report=<json file>] [--markdown=<md file>] [--save-baseline=<name>]
##     [--baseline=<name>] [--allow=<key>,<key>] [--base=<condition id>] [--figures=<id>,<id>] [--gate]
##
## Each run is a process of its own, and the conditions take turns, so that a drift of the machine's load falls on all of
## them. A run has a window where this script has one, or with --windowed-runs. On Windows nobody sees it, unless
## --show-windows is given. Headless runs give no GPU time. See docs/benchmark.md of godotGubbins for each argument.
extends SceneTree

const EXTENSION_PATH := "res://addons/gubbins/gubbins.gdextension"
const EXIT_NOT_RUN := 3
## Loaded only once the library is, since they name its classes.
const RUNNER := "res://addons/gubbins/benchmark/runner.gd"
const SINGLE_RUN := "res://addons/gubbins/benchmark/single_run.gd"


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	if not GDExtensionManager.is_extension_loaded(EXTENSION_PATH):
		printerr("benchmark: godotGubbins is not loaded. Open the project in the editor once.")
		quit(EXIT_NOT_RUN)
		return
	var arguments := {}
	for argument in OS.get_cmdline_user_args():
		var parts := argument.split("=", true, 1)
		arguments[parts[0].trim_prefix("--")] = parts[1] if parts.size() > 1 else ""
	var script: Script = load(SINGLE_RUN if arguments.has("single-run") else RUNNER)
	if script == null or not script.can_instantiate():
		printerr("benchmark: its own scripts did not load. Install the addon again.")
		quit(EXIT_NOT_RUN)
		return
	var code: int = await script.new().run(self, arguments)
	quit(code)
