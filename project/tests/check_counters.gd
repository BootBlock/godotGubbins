## Counters: the machine's and the process's counters. The regressions each check catches: the class, a method or a
## counter's id not registered, or a counter missing from the figure catalogue; the worker started, or a read made,
## while no counter is held; a held counter that never gets a value (the process's processor time, private and resident
## memory) or reads 0; the machine's processor use neither read nor explained; a GPU or video memory figure that reads a
## number, or no reason, on a run with no rendering adapter (on Linux, a budget of video memory read at all); a held
## counter that goes blank while its board rebuilds (its feed let go before the new one held it); reads that go on after
## the last holder let go, or a value shown after it; a resident memory that differs from the operating system's own
## tool (tasklist, ps) by more than a tenth; another process's processor time unread, or an unreadable one with no
## reason; a reason that names the graphics adapter or a system path; and the switched-off module, which must read
## nothing, start no worker and say why for every counter.
## Run with `-- --counters-off` (and `gubbins/modules/counters/enabled=false` in override.cfg) to check the
## switched-off module instead.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Capture := preload("res://tests/check_capture.gd")
const IDS := ["counter.process_cpu", "counter.machine_cpu", "counter.process_private", "counter.process_resident",
		"counter.gpu_load", "counter.gpu_load_others", "counter.video_memory_used", "counter.video_memory_budget", "counter.video_memory_total"]
const PROCESS_IDS := ["counter.process_cpu", "counter.process_private", "counter.process_resident"]
const ADAPTER_IDS := ["counter.gpu_load", "counter.gpu_load_others", "counter.video_memory_used", "counter.video_memory_budget",
		"counter.video_memory_total"]
## The platforms with a reader of the counters.
const READ_PLATFORMS := ["Windows", "Linux"]
const METHODS := ["get_ids", "is_available", "get_value", "get_reason_code", "get_reason", "private_bytes_now",
		"heap_bytes_now", "read_process", "is_reader_running", "get_read_count"]
## The longest a wait on the worker lasts before it counts as hung: the reads are a second apart, and a busy machine may
## start the worker late. Each wait ends as soon as what it waits for comes, so the limit is never a timing.
const HUNG_MSEC := 60_000
## How long the count of reads must hold still to show that the reader let go: more than two reads' interval.
const QUIET_MSEC := 2_500
## The most the resident memory may differ from the operating system's own tool's, as a share.
const RESIDENT_TOLERANCE := 0.10
## A block far larger than what the engine's other threads free between two counts of the heaps.
const HEAP_BLOCK_BYTES := 4_194_304


func run(checks: Checks, tree: SceneTree) -> void:
	_check_bindings(checks)
	if OS.get_cmdline_user_args().has("--counters-off"):
		await _check_switched_off(checks, tree)
		return
	checks.expect(GubbinsModules.is_enabled("counters"), "Counters runs by default")
	for id: String in IDS:
		checks.expect(GubbinsFigures.has(id), "%s is a figure" % id)
		checks.expect(GubbinsFigures.get_ids().has(id), "the catalogue lists %s" % id)
	await _check_unheld(checks, tree)
	if GubbinsModules.is_enabled("redline"):
		await _check_held(checks, tree)
	_check_processes(checks)


func _check_bindings(checks: Checks) -> void:
	checks.expect(ClassDB.class_exists("GubbinsCounters"), "GubbinsCounters is registered")
	for method: String in METHODS:
		checks.expect(ClassDB.class_has_method("GubbinsCounters", method), "GubbinsCounters.%s is bound" % method)
	checks.expect_eq(GubbinsCounters.get_ids(), PackedStringArray(IDS), "every counter's id is listed, in order")
	checks.expect_eq(GubbinsCounters.get_reason_code("counter.not_one"), -1, "an id that is no counter's has no reason")


## Nothing is read, and no worker started, while nothing holds a counter.
func _check_unheld(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsCounters.is_reader_running(), "no worker runs while no counter is held")
	var count := GubbinsCounters.get_read_count()
	await Checks.frames(tree, 3)
	checks.expect(not GubbinsCounters.is_reader_running(), "no worker starts over frames with no counter held")
	checks.expect_eq(GubbinsCounters.get_read_count(), count, "nothing is read with no counter held")
	for id: String in IDS:
		checks.expect_eq(GubbinsCounters.get_reason_code(id), GubbinsCounters.REASON_NOT_READ_YET,
				"%s is not read while unheld" % id)
		checks.expect(is_nan(GubbinsCounters.get_value(id)), "%s has no value while unheld" % id)


## A panel that shows every counter holds them: the process's read within seconds, every other read or explained,
## and nothing read once it closes.
func _check_held(checks: Checks, tree: SceneTree) -> void:
	var panel := Capture._panel_of(PackedStringArray(IDS))
	tree.root.add_child(panel)
	var started := Time.get_ticks_msec()
	while not _all_settled(PROCESS_IDS) and Time.get_ticks_msec() - started < HUNG_MSEC:
		await tree.process_frame
	checks.expect(GubbinsCounters.is_reader_running(), "holding a counter starts the worker")
	checks.expect(GubbinsCounters.get_read_count() > 0, "a held counter is read")
	var supported := READ_PLATFORMS.has(OS.get_name())
	for id: String in PROCESS_IDS:
		if supported:
			checks.expect(GubbinsCounters.is_available(id), "%s is read within %d ms (%s)" % [id, HUNG_MSEC,
					GubbinsCounters.get_reason(id)])
			checks.expect(GubbinsCounters.get_value(id) > 0.0, "%s reads above 0 (%s)" % [id,
					GubbinsCounters.get_value(id)])
		else:
			checks.expect_eq(GubbinsCounters.get_reason_code(id), GubbinsCounters.REASON_PLATFORM_UNSUPPORTED,
					"%s says this platform has no reader yet" % id)
	checks.expect(GubbinsCounters.is_available("counter.machine_cpu") or
			not GubbinsCounters.get_reason("counter.machine_cpu").is_empty(),
			"the machine's processor use is read or explained")
	if DisplayServer.get_name() == "headless":
		for id: String in ADAPTER_IDS:
			var expected := _headless_reasons(id, supported)
			checks.expect(expected.has(GubbinsCounters.get_reason_code(id)), "%s has no adapter headless (%d, one of %s)"
					% [id, GubbinsCounters.get_reason_code(id), expected])
			checks.expect(not GubbinsCounters.get_reason(id).is_empty(), "%s says why" % id)
	_check_reason_texts(checks)
	if supported:
		_check_resident(checks)
		_check_rebuild(checks, panel)

	var reads := GubbinsCounters.get_read_count()
	Capture._free_board(panel)
	checks.expect(await _reads_stop(tree), "the reads stop once the last holder lets go")
	checks.expect(GubbinsCounters.get_read_count() <= reads + 1, "and only the read in flight still ends (%d more)"
			% (GubbinsCounters.get_read_count() - reads))
	for id: String in IDS:
		checks.expect(is_nan(GubbinsCounters.get_value(id)), "%s shows no value once let go" % id)


## A board that rebuilds while it shows the counters (a new scale, theme, language or source) keeps them read: the
## old feed holds them until the new one does, so none goes blank and no rate waits for a new span.
func _check_rebuild(checks: Checks, panel: GubbinsBoard) -> void:
	var read: Array[String] = []
	for id: String in PROCESS_IDS:
		if GubbinsCounters.is_available(id):
			read.append(id)
	checks.expect(not read.is_empty(), "a counter is read before its board rebuilds")
	panel.set_ui_scale(panel.get_ui_scale())
	for id: String in read:
		checks.expect(GubbinsCounters.is_available(id), "%s keeps its value as its board rebuilds (%s)" % [id,
				GubbinsCounters.get_reason(id)])


## The reasons `id`, an adapter's counter, may give on a run with no rendering adapter: Linux has no budget of video
## memory and no load of the other programs at all, and may find no graphics device before it asks for the adapter.
static func _headless_reasons(id: String, supported: bool) -> Array:
	if not supported:
		return [GubbinsCounters.REASON_PLATFORM_UNSUPPORTED]
	if OS.get_name() != "Linux":
		return [GubbinsCounters.REASON_NO_RENDERING_ADAPTER]
	if id in ["counter.video_memory_budget", "counter.gpu_load_others"]:
		return [GubbinsCounters.REASON_NOT_ON_PLATFORM]
	return [GubbinsCounters.REASON_NO_RENDERING_ADAPTER, GubbinsCounters.REASON_NO_DRM_DEVICE]


## Whether the count of reads comes to hold still for `QUIET_MSEC` (a read in flight may still end first).
static func _reads_stop(tree: SceneTree) -> bool:
	var started := Time.get_ticks_msec()
	var count := GubbinsCounters.get_read_count()
	var held_since := started
	while Time.get_ticks_msec() - started < HUNG_MSEC:
		await tree.process_frame
		var now := GubbinsCounters.get_read_count()
		if now != count:
			count = now
			held_since = Time.get_ticks_msec()
		elif Time.get_ticks_msec() - held_since >= QUIET_MSEC:
			return true
	return false


## Whether each of `ids` has a value or a reason other than not read yet.
static func _all_settled(ids: Array) -> bool:
	for id: String in ids:
		if GubbinsCounters.get_reason_code(id) == GubbinsCounters.REASON_NOT_READ_YET:
			return false
	return true


## No reason names the graphics adapter or a system path.
func _check_reason_texts(checks: Checks) -> void:
	var adapter := RenderingServer.get_video_adapter_name().strip_edges()
	for id: String in IDS:
		var reason := GubbinsCounters.get_reason(id)
		checks.expect(adapter.is_empty() or not reason.contains(adapter), "%s's reason never names the adapter" % id)
		for path in ["/sys", "/proc", ":\\", "/dev"]:
			checks.expect(not reason.contains(path), "%s's reason names no system path (%s)" % [id, reason])


## The resident memory is the operating system's own tool's (Task Manager's "memory", tasklist's; ps's resident set
## size on Linux), within a tenth.
func _check_resident(checks: Checks) -> void:
	var output: Array = []
	var pid := OS.get_process_id()
	var windows := OS.get_name() == "Windows"
	var tool := "tasklist" if windows else "ps"
	var arguments := PackedStringArray(["/FI", "PID eq %d" % pid, "/FO", "CSV", "/NH"] if windows else
			["-o", "rss=", "-p", str(pid)])
	var code := OS.execute(tool, arguments, output)
	var resident := GubbinsCounters.get_value("counter.process_resident")
	checks.expect_eq(code, 0, "%s runs" % tool)
	if code != 0 or output.is_empty():
		return
	# Both give the memory in KiB: tasklist's as its last field, its digits grouped as the machine's locale writes
	# them ("123,456 K"); ps's alone.
	var fields := String(output[0]).strip_edges().split("\",\"")
	var digits := ""
	for character in fields[fields.size() - 1]:
		if character >= "0" and character <= "9":
			digits += character
	checks.expect(not digits.is_empty(), "%s gives the process's memory (%s)" % [tool, output[0]])
	if digits.is_empty():
		return
	var tool_bytes := float(digits.to_int()) * 1024.0
	checks.expect(absf(resident - tool_bytes) <= tool_bytes * RESIDENT_TOLERANCE,
			"the resident memory (%d) is %s's (%d) within a tenth" % [resident, tool, tool_bytes])


## A process's processor time and operations, and the process's private bytes now.
func _check_processes(checks: Checks) -> void:
	var own := GubbinsCounters.read_process(OS.get_process_id())
	var bad := GubbinsCounters.read_process(-1)
	checks.expect(not String(bad["reason"]).is_empty(), "a process that cannot be read says why")
	checks.expect_eq(float(bad["processor_seconds"]), -1.0, "and has no processor time")
	if not READ_PLATFORMS.has(OS.get_name()):
		checks.expect(not String(own["reason"]).is_empty(), "this platform says it cannot read a process yet")
		return
	checks.expect(String(own["reason"]).is_empty(), "the game's own process is read (%s)" % own["reason"])
	checks.expect(float(own["processor_seconds"]) >= 0.0, "its processor time is read")
	checks.expect(int(own["operations"]) >= 0, "its operations are read")
	checks.expect(GubbinsCounters.private_bytes_now() > 0, "the private bytes are read now")
	_check_heap_bytes(checks)


## The engine's own allocations are in the count of the heaps, or the platform says that it has none.
func _check_heap_bytes(checks: Checks) -> void:
	var before := GubbinsCounters.heap_bytes_now()
	if before < 0:
		checks.expect(not Checks.system_counts_heaps(), "the heaps are counted on a system that has the count")
		checks.leave_out("the bytes the heaps have allocated", "this platform has no count of them")
		return
	var block := PackedByteArray()
	block.resize(HEAP_BLOCK_BYTES)
	var grown := GubbinsCounters.heap_bytes_now() - before
	checks.expect(grown >= HEAP_BLOCK_BYTES, "the heaps grow by a block of %d bytes (%d)" % [HEAP_BLOCK_BYTES, grown])


## With Counters off, nothing is read, no worker starts, and every counter says the module is off.
func _check_switched_off(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsModules.is_enabled("counters"), "Counters is switched off")
	for id: String in IDS:
		checks.expect(not GubbinsFigures.has(id), "%s is no figure" % id)
		checks.expect_eq(GubbinsFigures.get_missing_module(id), "counters", "%s is left out quietly" % id)
		checks.expect_eq(GubbinsCounters.get_reason_code(id), GubbinsCounters.REASON_MODULE_OFF,
				"%s says the module is off" % id)
		checks.expect(not GubbinsCounters.get_reason(id).is_empty(), "%s says why" % id)
		checks.expect(is_nan(GubbinsCounters.get_value(id)), "%s has no value" % id)
	checks.expect_eq(GubbinsCounters.private_bytes_now(), -1, "no private bytes are read")
	checks.expect_eq(GubbinsCounters.heap_bytes_now(), -1, "the heaps are not counted")
	checks.expect(not String(GubbinsCounters.read_process(OS.get_process_id())["reason"]).is_empty(),
			"no process is read")
	if GubbinsModules.is_enabled("redline"):
		var overlay := Capture._overlay_of(PackedStringArray(IDS))
		tree.root.add_child(overlay)
		await Checks.frames(tree, 3)
		Capture._free_board(overlay)
	checks.expect(not GubbinsCounters.is_reader_running(), "no worker starts")
	checks.expect_eq(GubbinsCounters.get_read_count(), 0, "nothing is read")
