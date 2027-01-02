## One run of a benchmark under one condition, in this process: `run.gd` starts it once a condition a round. It loads the
## scene, calls the benchmark's starter, records, and writes what it measured to the file that `--single-run` names.
extends RefCounted

const EXIT_DONE := 0
const EXIT_NOT_RUN := 3
## Over `time_limit_s`.
const EXIT_TOO_LONG := 4
const SECONDS_BETWEEN_LOOKS := 0.25
## The frames a scene may take to become the current one.
const FRAMES_TO_LOAD := 600


func run(tree: SceneTree, arguments: Dictionary) -> int:
	var benchmark := load(arguments.get("benchmark", "")) as GubbinsBenchmark
	if benchmark == null:
		return _fail("the benchmark did not load")
	var condition: String = arguments.get("condition", "")
	_end_after(tree, benchmark.time_limit_s)
	_set_pace(benchmark)
	seed(benchmark.random_seed)
	var recorder := GubbinsBenchmarkRun.new()
	recorder.listen()
	if not benchmark.scene.is_empty() and not await _load_scene(tree, benchmark.scene):
		return _fail("the scene did not load: " + benchmark.scene)
	# Kept until the run ends: it may drive the work.
	var starter: Object = null
	if benchmark.starter != null:
		starter = benchmark.starter.new()
		if starter == null or not starter.has_method(&"start"):
			return _fail("the starter has no start method")
		if starter is Node:
			tree.root.add_child(starter)
		var found := benchmark.find_condition(condition)
		var options: Dictionary = found.options.duplicate(true) if found != null else {}
		var said: Variant = await starter.call(&"start", tree, recorder, options)
		# A script error ends the method with null, and the work it did not start must not be measured.
		if said is not Dictionary:
			return _fail("the starter's start method did not return a Dictionary")
		recorder.host_settings = said
	# Again, since a game sets its own as it loads.
	_set_pace(benchmark)
	if not recorder.record(benchmark, condition):
		return _fail("the run did not start. Turn the benchmark module on")
	var measured: Dictionary = await recorder.finished
	var file := FileAccess.open(arguments["single-run"], FileAccess.WRITE)
	if file == null or not file.store_string(JSON.stringify(measured, "", false)):
		return _fail("the run could not be written")
	file.close()
	return EXIT_DONE


## Ends the run itself `seconds` after the start of the engine: a program that draws must not be ended from outside where that
## can be helped.
func _end_after(tree: SceneTree, seconds: float) -> void:
	# The time of a timer is not real under a fixed step, so it only says when to look.
	while Time.get_ticks_msec() < seconds * 1000.0:
		await tree.create_timer(SECONDS_BETWEEN_LOOKS, true, false, true).timeout
	printerr("benchmark: the run ends itself, because it took more than time_limit_s, %s seconds." % seconds)
	tree.quit(EXIT_TOO_LONG)


## Sets the pace that a benchmark promises: its own frame cap, and no vertical sync.
func _set_pace(benchmark: GubbinsBenchmark) -> void:
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	Engine.max_fps = benchmark.max_fps


func _load_scene(tree: SceneTree, path: String) -> bool:
	if tree.change_scene_to_file(path) != OK:
		return false
	for frame in FRAMES_TO_LOAD:
		await tree.process_frame
		if tree.current_scene != null:
			return true
	return false


func _fail(message: String) -> int:
	printerr("benchmark: ", message, ".")
	return EXIT_NOT_RUN
