## Redline, the panel and the overlay. The regressions each check catches: a hidden or disabled board that still
## processes, holds a probe, polls a source or leaves a frame signal connected (zero work while hidden); a shipped
## preset that names a figure no one knows; a board that shapes text when nothing it shows changed; a panel or overlay
## that allocates while its values hold still (in the engine's memory, or natively, in the heaps of the process),
## or grows over a minute's soak of changing values; a board that
## refreshes a due group's rows all in one frame (the burst that broke the peak target) or skips one of them; pins the
## overlay does not follow; two boards that hide a source under each other; a board whose text takes a canvas item a
## row again instead of its glyph batch; a board whose glyph layers pile up as it is restyled (text that keeps a layer
## of an old font size drawn); text drawn from glyphs that its font no longer has; a font the batch cannot draw (MSDF) that leaves its rows undrawn; a panel whose
## minimum width leaves out its footer, so the footer's label runs into its costs; a graph that moves only when it
## is drawn (by every sample since its last draw at once), or whose lag grows by the frames it was hidden; a value
## within its budget drawn in a colour of its own (every value green), or one past it not in the bad colour; a board
## that does not ease in as it is shown, keeps a tween running when idle or hidden, or eases a toggle hit twice; and a
## tab change whose indicator jumps (or slides from anywhere but the tab it leaves), that keeps moving once it landed,
## that eases a change straight after another, or whose indicator slides under reduced motion.
## Run with `-- --redline-off` (and `gubbins/modules/redline/enabled=false` in override.cfg) to check the switched-off
## module instead: then every board must do nothing at all.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const PRESETS := ["res://addons/gubbins/layouts/full.tres", "res://addons/gubbins/layouts/compact.tres"]
const DEFAULT_PINS := "res://addons/gubbins/layouts/default_pins.tres"
## Long enough for the engine's own one-off caches (the font's glyph pages) to settle before a window measures.
const WARM_UP_FRAMES := 120
const STILL_FRAMES := 600
## The time between two samples of `TestSource`.
const SAMPLE_USEC := 16_667
## The planted faults of `_check_measures`: the frames of a window, the stall, and the rate of a source sampled too
## seldom.
const PLANTED_FRAMES := 120
const PLANTED_STALL_MSEC := 4000
## A rate whose interval no window lasts, however long its frames are.
const SELDOM_HZ := 0.001
## The soak's length, in two halves: the first may settle once, the second must not grow at all.
const SOAK_HALF_SECONDS := 30.0
## What the soak's first half may keep: one more text a row than the boards started with, never a growing amount.
const SOAK_SETTLE_BYTES := 4096
## What the heaps of the process may grow by in a window past the control's middle one, and be quiet. Measured on Windows
## in 48 groups of windows with no leak (12 idle, 12 of still boards, 24 with memory taken once): 16 at most.
const HEAP_NOISE_BYTES := 256
## The smallest leak over a window that the heap check finds, which `_check_heap_measure` plants: one block, which takes
## 48 bytes more than its size. Measured: 256 bytes were found 12 times of 12, 128 bytes never.
const SMALLEST_LEAK_BYTES := 256
## More than any count of bytes.
const MAX_BYTES := 9_223_372_036_854_775_807
## Memory taken once, as a cache is filled.
const TAKEN_ONCE_BYTES := 4_194_304
## The windows of a heap measurement, and how many of them must grow for a leak: more than half. A leak grows every one.
## The heaps are those of the whole process, so what its other threads take counts too (seen on a build server: 11,148
## bytes in two windows of three); up to three such windows are no leak. The limit of the rule: memory lost in fewer than
## four windows of the seven is not found.
const HEAP_WINDOWS := 7
const LEAK_WINDOWS := 4
## What other threads took on that build server.
const FOREIGN_BYTES := 11_148
## The frames whose lowest reading counts as the engine's static memory at an end of a watched window. A deferred call
## holds its memory until the queue runs it (the hitch recorder defers one for each hitch, and a busy machine makes
## hitches), so one frame's reading may count it; memory that a board keeps is in every reading.
const MEMORY_FRAMES := 8
## The wide source's rows and rate: few dues, many rows each, so a burst would show.
const WIDE_ROWS := 12
const WIDE_RATE_HZ := 4.0
## The spread check's fixed step: the frames in a due's interval, the dues it steps through, and the frames' time a
## stalled frame lasts.
const SPREAD_FRAMES := 10
const SPREAD_DUES := 3
const STALL_FRAMES := 4
## The sizes a restyle check scales a board to, ending at the size it started at.
const RESTYLE_SCALES := [1.5, 2.0, 1.25, 1.0]
## The footer's label, and a translation of it far wider than any row's label.
const FOOTER_KEY := &"Panel cost"
const LONG_FOOTER := "The panel's own cost a frame, its mean and its worst over the last ten seconds"
## A footer cost as wide as a slow frame's: the footer shows each cost in milliseconds to three places.
const FOOTER_COST := "88.888 ms"
## Longer than two turns of the footer, which reads its costs once a second.
const FOOTER_WATCHED_MSEC := 2_500
## The frame rate the graph scroll check runs at, so a graph's draws are some frames apart; the frames it watches the
## scroll over; and the frames it hides the panel for, more than any lag a graph may hold (a quarter of its samples).
const SCROLL_FPS := 60
const SCROLL_FRAMES := 60
const SCROLL_HIDDEN_FRAMES := 240
## Far longer than any eased change takes: the most a check waits for a board to come to rest.
const SETTLE_SECONDS := 2.0
## Longer than a board's retrigger window (150 ms), so the next change eases again.
const RETRIGGER_SECONDS := 0.25
## Long enough for a frame figure (read four times a second) to be read and shown.
const READ_SECONDS := 0.75
## The frames a board must stay still for once it came to rest.
const IDLE_FRAMES := 30


## A host whose frame budgets are all `budget` milliseconds.
class BudgetHost extends GubbinsHost:
	var budget := 1.0

	func _budget(_figure: StringName, _tier: StringName) -> float:
		return budget


## A host that translates the footer's label to `LONG_FOOTER` and keeps every other key.
class LongFooterHost extends GubbinsHost:
	func _translate(key: StringName) -> String:
		return LONG_FOOTER if key == FOOTER_KEY else String(key)


## A source of two rows: constant values, or values that change every sample.
class TestSource extends GubbinsSource:
	var changing := false
	var rate_hz := 60.0
	var samples := 0

	func _get_rows() -> Array[GubbinsRowSpec]:
		var first := GubbinsRowSpec.new()
		first.id = &"first"
		first.label_key = &"First"
		first.unit = GubbinsRowSpec.UNIT_MILLISECONDS
		first.precision = 2
		var second := GubbinsRowSpec.new()
		second.id = &"second"
		second.label_key = &"Second"
		second.unit = GubbinsRowSpec.UNIT_COUNT
		return [first, second]

	func _get_rate_hz() -> float:
		return rate_hz

	func _sample(_now_usec: int) -> PackedFloat64Array:
		samples += 1
		if changing:
			return PackedFloat64Array([float(samples) * 0.37, float(samples * 13)])
		return PackedFloat64Array([4.25, 1234.0])


## Blocks of memory to keep, `blocks[n]` bytes in the window `n` of a heap measurement, none where it is 0.
class Grower:
	var blocks := PackedInt64Array()
	var kept: Array[PackedByteArray] = []

	func _init(block_bytes: PackedInt64Array) -> void:
		blocks = block_bytes
		# At its full size from the start, so that only the blocks it keeps grow the heaps.
		kept.resize(blocks.size())

	func grow(window: int) -> void:
		if blocks[window] > 0:
			var block := PackedByteArray()
			block.resize(blocks[window])
			kept[window] = block


## A source of `WIDE_ROWS` rows, every one changing at each sample, sampled `WIDE_RATE_HZ` times a second.
class WideSource extends GubbinsSource:
	var samples := 0

	func _get_rows() -> Array[GubbinsRowSpec]:
		var rows: Array[GubbinsRowSpec] = []
		for index in WIDE_ROWS:
			var row := GubbinsRowSpec.new()
			row.id = StringName("row_%d" % index)
			row.label_key = StringName("Row %d" % index)
			row.unit = GubbinsRowSpec.UNIT_COUNT
			rows.append(row)
		return rows

	func _get_rate_hz() -> float:
		return WIDE_RATE_HZ

	func _sample(_now_usec: int) -> PackedFloat64Array:
		samples += 1
		var values := PackedFloat64Array()
		for index in WIDE_ROWS:
			values.append(float(samples * 100 + index))
		return values


func run(checks: Checks, tree: SceneTree) -> void:
	if OS.get_cmdline_user_args().has("--redline-off"):
		await _check_switched_off(checks, tree)
		return
	checks.expect(GubbinsModules.is_enabled("redline"), "Redline runs by default")
	_check_presets(checks)
	# Each stands alone, so several runs can share them.
	for step: Callable in [_check_zero_while_hidden, _check_shared_source, _check_still, _check_measures,
			_check_heap_measure, _check_soak, _check_spread, _check_pins, _check_draw_items, _check_restyle,
			_check_cleared_font, _check_msdf_fallback, _check_footer_fits, _check_footer_costs, _check_graph_scroll, _check_value_colours, _check_curve_words, _check_cost_words,
			_check_open_motion, _check_tab_motion]:
		if checks.is_mine():
			await step.call(checks, tree)


## Waits a frame, then at least `count` more and at least `seconds`, and answers what moved over that window: the frames
## it lasted, the first frame (from 1) at which the object count moved (0 when it held), the change of the object count
## and of the engine's static memory, and `paced_usec`, the window's time with no frame counted for more than one
## sample of `TestSource`. The baseline is taken inside this coroutine, after its first wait: a waiting coroutine is
## itself an object (its GDScriptFunctionState), so a baseline taken by its caller before the call would count it.
func _watch(tree: SceneTree, count: int, seconds := 0.0) -> Dictionary:
	await tree.process_frame
	var objects := Performance.get_monitor(Performance.OBJECT_COUNT)
	var memory := OS.get_static_memory_usage()
	for frame in MEMORY_FRAMES - 1:
		await tree.process_frame
		memory = mini(memory, OS.get_static_memory_usage())
	var started := Time.get_ticks_usec()
	var moved_at := 0
	var frames := 0
	var paced_usec := 0
	var frame_began := started
	while frames < count or Time.get_ticks_usec() - started < seconds * 1_000_000.0:
		await tree.process_frame
		frames += 1
		var frame_ended := Time.get_ticks_usec()
		paced_usec += mini(frame_ended - frame_began, SAMPLE_USEC)
		frame_began = frame_ended
		if moved_at == 0 and Performance.get_monitor(Performance.OBJECT_COUNT) != objects:
			moved_at = frames
	var objects_now := Performance.get_monitor(Performance.OBJECT_COUNT)
	var memory_now := OS.get_static_memory_usage()
	for frame in MEMORY_FRAMES - 1:
		await tree.process_frame
		memory_now = mini(memory_now, OS.get_static_memory_usage())
	return {
		"frames": frames,
		"paced_usec": paced_usec,
		"moved_at": moved_at,
		"objects": objects_now - objects,
		"memory": memory_now - memory,
	}


## What the bytes that the heaps of the process have allocated grow by in each window of `count` frames, for
## `_heaps_leak`. There are `HEAP_WINDOWS` windows, whatever they show; the last ones are left out only where they can no
## longer change the answer for `limit`. These windows are its own: what a caller makes between two reads would count.
## `planted` grows in the middle of each window.
func _heap_growth(tree: SceneTree, count: int, limit: int, planted: Grower = null) -> PackedInt64Array:
	var grown := PackedInt64Array()
	var over := 0
	# A first round of waits, not counted: a coroutine that goes on for the first time keeps memory of its own.
	await _settled_heap_bytes(tree)
	await Checks.frames(tree, 1)
	while over < LEAK_WINDOWS and grown.size() - over <= HEAP_WINDOWS - LEAK_WINDOWS:
		var before := await _settled_heap_bytes(tree)
		await Checks.frames(tree, count >> 1)
		if planted != null:
			planted.grow(grown.size())
		await Checks.frames(tree, count - (count >> 1))
		var after := await _settled_heap_bytes(tree)
		grown.append(after - before)
		over += int(after - before > limit)
	return grown


## Whether `grown`, of `_heap_growth`, shows a leak: more than `limit` bytes in `LEAK_WINDOWS` windows.
static func _heaps_leak(grown: PackedInt64Array, limit: int) -> bool:
	var over := 0
	for bytes in grown:
		over += int(bytes > limit)
	return over >= LEAK_WINDOWS


## The middle one of `grown`, the lower of two.
static func _middle_of(grown: PackedInt64Array) -> int:
	var sorted := grown.duplicate()
	sorted.sort()
	return sorted[(sorted.size() - 1) >> 1]


## The least the heaps hold over `MEMORY_FRAMES` frames, as `_watch` reads the engine's memory, and for its reason. Each
## read comes after a wait: the state of every waiting caller is on the heap too, and before the first wait it is not.
static func _settled_heap_bytes(tree: SceneTree) -> int:
	var least := MAX_BYTES
	for frame in MEMORY_FRAMES:
		await tree.process_frame
		least = mini(least, GubbinsCounters.heap_bytes_now())
	return least


## Why the heaps cannot be counted here, or empty where they can.
static func _no_heap_reason() -> String:
	if not GubbinsModules.is_enabled("counters"):
		return "Counters does not run"
	return "" if GubbinsCounters.heap_bytes_now() >= 0 else "this platform has no count of the heaps' bytes"


## Waits until none of `boards` eases a change, for at most `SETTLE_SECONDS` of the time that the changes themselves
## have moved on by. The machine's clock cannot say that: in one long frame it passes the limit before a change moves at
## all.
static func _settle(boards: Array, tree: SceneTree) -> void:
	var moved := 0.0
	# A change moves on by a frame's step after the frame's start, which is where this wait goes on.
	var step := 0.0
	while moved < SETTLE_SECONDS:
		var moving := false
		for board: GubbinsBoard in boards:
			moving = moving or board.is_moving()
		if not moving:
			return
		await tree.process_frame
		moved += step
		step = tree.root.get_process_delta_time()


## Waits at least `seconds`, a frame at a time.
static func _wait_seconds(tree: SceneTree, seconds: float) -> void:
	var started := Time.get_ticks_usec()
	while Time.get_ticks_usec() - started < seconds * 1_000_000.0:
		await tree.process_frame


## Whether `board` eases nothing over the next `IDLE_FRAMES` frames.
static func _stays_still(board: GubbinsBoard, tree: SceneTree) -> bool:
	var still := true
	for frame in IDLE_FRAMES:
		await tree.process_frame
		still = still and not board.is_moving()
	return still


## The fewest samples `TestSource` may have over the `watched` window. It asks for one each `SAMPLE_USEC`: half of that,
## since a sample waits for the next frame. A frame gives one sample at most, so a long one (a stall of a busy machine)
## counts for one.
static func _fewest_samples(watched: Dictionary) -> int:
	return ceili(watched.paced_usec / float(SAMPLE_USEC) * 0.5)


func _check_presets(checks: Checks) -> void:
	for path: String in PRESETS:
		var layout: GubbinsLayout = load(path)
		checks.expect(layout != null and not layout.tabs.is_empty(), "%s loads with tabs" % path)
		if layout == null:
			continue
		for tab: GubbinsLayoutTab in layout.tabs:
			for id in tab.items:
				checks.expect(GubbinsFigures.has(id) or not GubbinsFigures.get_missing_module(id).is_empty(),
						"%s names %s, a figure that exists (or one of a module that does not run)" % [path, id])
	var pins: GubbinsPins = load(DEFAULT_PINS)
	checks.expect(pins != null and pins.ids.size() == 6, "the shipped pins are the summary of the frame and five figures")
	for id in pins.ids if pins != null else PackedStringArray():
		checks.expect(GubbinsFigures.has(id), "the shipped pins name %s, a figure that exists" % id)


func _check_zero_while_hidden(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var connections := Checks.frame_connections(tree)
	var panel := GubbinsPanelView.new()
	panel.probes = probes
	panel.visible = false
	panel.size = Vector2(420, 640)
	tree.root.add_child(panel)
	await Checks.frames(tree, 2)
	checks.expect(not panel.is_active(), "a hidden panel is not active")
	checks.expect(not panel.is_processing(), "a hidden panel does not process")
	checks.expect(not probes.is_any_on(), "a hidden panel holds no probe")

	panel.visible = true
	await Checks.frames(tree, 2)
	checks.expect(panel.is_active() and panel.is_processing(), "a shown panel works")
	checks.expect(probes.is_sampler_on(), "a shown Overview holds the sampler")
	checks.expect_eq(probes.get_render_time_viewport_count(), 1, "a shown Overview measures its viewport's GPU time")
	checks.expect(panel.get_row_count() > 0, "a shown panel shows rows")
	checks.expect(panel.get_tab_count() >= 2, "the default layout has its tabs")

	panel.visible = false
	await Checks.frames(tree, 2)
	checks.expect(not panel.is_processing(), "a panel hidden again does not process")
	checks.expect(not probes.is_any_on(), "a panel hidden again holds no probe")
	checks.expect_eq(Checks.frame_connections(tree), connections, "a panel hidden again leaves no frame signal connected")

	panel.visible = true
	await Checks.frames(tree, 1)
	tree.root.remove_child(panel)
	checks.expect(not probes.is_any_on(), "a panel taken out of the tree holds no probe")
	checks.expect(not panel.is_processing(), "a panel out of the tree does not process")
	panel.free()


func _check_shared_source(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	GubbinsFigures.register_source(&"shared", source)
	var first := _overlay_of(PackedStringArray(["shared/first"]))
	var second := _overlay_of(PackedStringArray(["shared/first"]))
	tree.root.add_child(first)
	tree.root.add_child(second)
	await Checks.frames(tree, 2)
	checks.expect(source.is_shown(), "a source two overlays show is shown")
	second.visible = false
	await Checks.frames(tree, 1)
	checks.expect(source.is_shown(), "one overlay hidden does not hide the source the other shows")
	first.visible = false
	await Checks.frames(tree, 1)
	checks.expect(not source.is_shown(), "the last overlay hidden hides the source")
	var sampled := source.samples
	await Checks.frames(tree, 4)
	checks.expect_eq(source.samples, sampled, "a hidden source is never sampled")
	first.free()
	second.free()
	GubbinsFigures.unregister_source(&"shared")


## A panel and an overlay whose values hold still: after their first sample the overlay shapes no text, the panel
## writes no more than its footer's own cost (two values a second), and neither makes an object or allocates.
func _check_still(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	var no_heap := _no_heap_reason()
	var control: Dictionary = await _watch(tree, STILL_FRAMES)
	var idle := PackedInt64Array([0])
	if no_heap.is_empty():
		idle = await _heap_growth(tree, STILL_FRAMES, HEAP_NOISE_BYTES)
	var boards := _show_boards(tree, &"still", source)
	await Checks.frames(tree, WARM_UP_FRAMES)
	# Their open's tweens end (and the engine frees their steps) before the window opens.
	await _settle(boards, tree)
	var writes := _writes_of(boards)
	var samples := source.samples
	var watched: Dictionary = await _watch(tree, STILL_FRAMES)
	for board: GubbinsBoard in boards:
		checks.expect_eq(board.get_row_count(), 2, "the %s shows the source's two rows" % board.get_class())
	var expected := _fewest_samples(watched)
	checks.expect(source.samples - samples >= expected, "the source was sampled at its rate while shown (%d, %d expected)"
			% [source.samples - samples, expected])
	var texts := _writes_of(boards)
	checks.expect_eq(texts[1] - writes[1], 0, "values that hold still make the overlay shape no text")
	checks.expect(texts[0] - writes[0] <= watched.frames, "values that hold still make the panel write no more than "
			+ "its footer (%d texts over %d frames)" % [texts[0] - writes[0], watched.frames])
	checks.expect_eq(watched.objects, control.objects, "values that hold still make no object (control window: %s; " %
			control + "the count first moved at frame %d)" % watched.moved_at)
	if OS.is_debug_build():
		checks.expect(watched.memory <= control.memory, "values that hold still allocate nothing beyond the control "
				+ "(%d bytes, control %d)" % [watched.memory, control.memory])
	# The native allocations the engine's memory does not count.
	if no_heap.is_empty():
		var limit := maxi(_middle_of(idle), 0) + HEAP_NOISE_BYTES
		var grown := await _heap_growth(tree, STILL_FRAMES, limit)
		checks.expect(not _heaps_leak(grown, limit), "values that hold still grow the heaps no more than the control "
				+ "(bytes in each window: %s, control: %s)" % [grown, idle])
	else:
		checks.leave_out("whether values that hold still leak native memory", no_heap)
	_hide_boards(boards, &"still")


## What `_check_still` measures with, on planted faults: a source sampled too seldom is found, and a stalled frame is
## not taken for one.
func _check_measures(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	var boards := _show_boards(tree, &"measures", source)
	await Checks.frames(tree, WARM_UP_FRAMES)
	var samples := source.samples
	# In the middle of the window, which opens after `MEMORY_FRAMES` frames.
	var stalls_at := Engine.get_process_frames() + PLANTED_FRAMES / 2
	var stall := func() -> void:
		if Engine.get_process_frames() == stalls_at:
			OS.delay_msec(PLANTED_STALL_MSEC)
	tree.process_frame.connect(stall)
	var began := Time.get_ticks_usec()
	var watched: Dictionary = await _watch(tree, PLANTED_FRAMES)
	checks.expect(source.samples - samples >= _fewest_samples(watched), "a stalled frame is no lost sample (%d, %d expected)"
			% [source.samples - samples, _fewest_samples(watched)])
	checks.expect(Time.get_ticks_usec() - began - watched.paced_usec > PLANTED_STALL_MSEC * 900, "the stall was in the window")
	tree.process_frame.disconnect(stall)
	_hide_boards(boards, &"measures")

	var seldom := TestSource.new()
	seldom.rate_hz = SELDOM_HZ
	boards = _show_boards(tree, &"measures", seldom)
	await Checks.frames(tree, WARM_UP_FRAMES)
	samples = seldom.samples
	watched = await _watch(tree, PLANTED_FRAMES)
	checks.expect(samples > 0 and seldom.samples - samples < _fewest_samples(watched),
			"a source sampled too seldom is found (%d, %d expected)" % [seldom.samples - samples, _fewest_samples(watched)])
	_hide_boards(boards, &"measures")


## What `_check_still` finds native leaks with, on planted growth: the smallest leak it promises is found, also where it
## misses a window or two, and memory taken once or by another thread is not taken for one.
func _check_heap_measure(checks: Checks, tree: SceneTree) -> void:
	var no_heap := _no_heap_reason()
	if not no_heap.is_empty():
		checks.leave_out("whether a planted native leak is found", no_heap)
		return
	var small := SMALLEST_LEAK_BYTES
	var foreign := FOREIGN_BYTES
	var cases := {
		"a leak of %d bytes a window" % small: [[small, small, small, small, small, small, small], true],
		"a leak that misses two windows": [[small, 0, small, small, 0, small, small], true],
		"memory taken once": [[TAKEN_ONCE_BYTES, 0, 0, 0, 0, 0, 0], false],
		"memory that another thread takes in two windows of the first three": [[foreign, 0, foreign, 0, 0, 0, 0], false],
	}
	# The plants need frames and no time, so an engine with no window does not sleep in them.
	var sleep := OS.low_processor_usage_mode_sleep_usec
	OS.low_processor_usage_mode_sleep_usec = 1
	for what: String in cases:
		var planted := Grower.new(PackedInt64Array(cases[what][0]))
		var grown := await _heap_growth(tree, PLANTED_FRAMES, HEAP_NOISE_BYTES, planted)
		checks.expect_eq(_heaps_leak(grown, HEAP_NOISE_BYTES), cases[what][1],
				"%s is%s a leak (bytes in each window: %s)" % [what, "" if cases[what][1] else " not", grown])
	OS.low_processor_usage_mode_sleep_usec = sleep


## A panel and an overlay whose values change every sample, for a minute: they write each change, the first half may
## settle once, and the second half grows neither the object count nor the engine's static memory beyond an idle
## control window of the same length.
func _check_soak(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	source.changing = true
	var control: Dictionary = await _watch(tree, 0, SOAK_HALF_SECONDS)
	var boards := _show_boards(tree, &"soak", source)
	await Checks.frames(tree, WARM_UP_FRAMES)
	var writes := _writes_of(boards)
	var samples := source.samples
	var first: Dictionary = await _watch(tree, 0, SOAK_HALF_SECONDS)
	var second: Dictionary = await _watch(tree, 0, SOAK_HALF_SECONDS)
	var texts := _writes_of(boards)
	# Each sample changes both rows; a due that finds no new sample rewrites nothing.
	for index in boards.size():
		checks.expect(texts[index] - writes[index] >= source.samples - samples and source.samples > samples,
				"the %s writes changing values (%d texts for %d samples)" % [boards[index].get_class(),
				texts[index] - writes[index], source.samples - samples])
	checks.expect_eq(second.objects, control.objects, "a soak makes no lasting object (control window: %s)" % control)
	if OS.is_debug_build():
		var settled: int = first.memory - control.memory
		checks.expect(settled <= SOAK_SETTLE_BYTES, "a soak settles within %d bytes (%d beyond the control)"
				% [SOAK_SETTLE_BYTES, settled])
		var growth: int = second.memory - control.memory
		checks.expect(growth <= 0, "a settled soak of changing values does not grow (%d bytes beyond the control)"
				% growth)
	_hide_boards(boards, &"soak")


## An overlay of a wide source, worked on a fixed step, so no frame's real length moves the count: each due's rows are
## spread over the frames of its interval, and every one is written once.
func _check_spread(checks: Checks, tree: SceneTree) -> void:
	var source := WideSource.new()
	GubbinsFigures.register_source(&"wide", source)
	var overlay := _overlay_of(_wide_ids(&"wide", WIDE_ROWS))
	tree.root.add_child(overlay)
	checks.expect_eq(overlay.get_row_count(), WIDE_ROWS, "the overlay shows every wide row")
	var interval := int(1_000_000.0 / WIDE_RATE_HZ)
	var step := interval / SPREAD_FRAMES
	# Later than any due so far by more than an interval, so the first step starts the schedule afresh.
	var now := Time.get_ticks_usec() + 4 * interval
	var share := ceili(float(WIDE_ROWS) / SPREAD_FRAMES)
	for due in SPREAD_DUES:
		var samples := source.samples
		var due_writes := overlay.get_text_writes()
		var most := 0
		for frame in SPREAD_FRAMES:
			var writes := overlay.get_text_writes()
			overlay.work_at(now, step)
			most = maxi(most, overlay.get_text_writes() - writes)
			now += step
		checks.expect_eq(source.samples - samples, 1, "a due samples the wide source once (due %d)" % due)
		checks.expect_eq(most, share, "a due's rows are spread over its frames, the most in one (due %d)" % due)
		checks.expect_eq(overlay.get_text_writes() - due_writes, WIDE_ROWS, "every row of a due is written once (due %d)"
				% due)
	# A frame that stalls writes the rows of the time it lasted, so the due still ends in time, and never the rest at once.
	var stalled_writes := overlay.get_text_writes()
	overlay.work_at(now, step)
	now += STALL_FRAMES * step
	var before := overlay.get_text_writes()
	overlay.work_at(now, STALL_FRAMES * step)
	var burst := overlay.get_text_writes() - before
	var bound := ceili(float(WIDE_ROWS * STALL_FRAMES) / SPREAD_FRAMES)
	checks.expect(burst > share and burst <= bound, "a stalled frame writes the rows of its own time (%d, at most %d)"
			% [burst, bound])
	for frame in SPREAD_FRAMES - STALL_FRAMES - 1:
		now += step
		overlay.work_at(now, step)
	checks.expect_eq(overlay.get_text_writes() - stalled_writes, WIDE_ROWS, "a due with a stalled frame ends in time")
	overlay.free()
	GubbinsFigures.unregister_source(&"wide")


## An overlay, not yet in the tree, that shows `ids` from pins of its own.
func _overlay_of(ids: PackedStringArray) -> GubbinsOverlay:
	var pins := GubbinsPins.new()
	pins.ids = ids
	var overlay := GubbinsOverlay.new()
	overlay.pins = pins
	return overlay


## Registers `source` as `key` and shows a panel and an overlay of its two rows: [panel, overlay].
func _show_boards(tree: SceneTree, key: StringName, source: TestSource) -> Array[GubbinsBoard]:
	GubbinsFigures.register_source(key, source)
	var rows := PackedStringArray([key + "/first", key + "/second"])
	var tab := GubbinsLayoutTab.new()
	tab.title_key = key
	tab.items = rows
	var tabs: Array[GubbinsLayoutTab] = [tab]
	var layout := GubbinsLayout.new()
	layout.tabs = tabs
	var panel := GubbinsPanelView.new()
	panel.layout = layout
	panel.size = Vector2(420, 320)
	var boards: Array[GubbinsBoard] = [panel, _overlay_of(rows)]
	for board in boards:
		tree.root.add_child(board)
	return boards


## Frees the boards `_show_boards` made and unregisters their source.
func _hide_boards(boards: Array[GubbinsBoard], key: StringName) -> void:
	for board in boards:
		board.free()
	GubbinsFigures.unregister_source(key)


## The texts each board has written so far.
func _writes_of(boards: Array[GubbinsBoard]) -> Array[int]:
	var writes: Array[int] = []
	for board in boards:
		writes.append(board.get_text_writes())
	return writes


func _check_pins(checks: Checks, tree: SceneTree) -> void:
	var overlay := _overlay_of(PackedStringArray(["fps"]))
	var pins := overlay.pins
	tree.root.add_child(overlay)
	await Checks.frames(tree, 2)
	checks.expect_eq(overlay.get_row_count(), 1, "the overlay shows its one pin")
	checks.expect(pins.toggle("draw_calls"), "toggling a new figure pins it")
	await Checks.frames(tree, 1)
	checks.expect_eq(overlay.get_row_count(), 2, "the overlay follows a new pin")
	checks.expect(not pins.toggle("fps"), "toggling a pinned figure unpins it")
	await Checks.frames(tree, 1)
	checks.expect_eq(overlay.get_row_count(), 1, "the overlay follows an unpin")
	overlay.free()


## Overlays of a few and of many changing rows draw their text with the same canvas items: the glyph batch's, whose
## count does not grow with the rows.
func _check_draw_items(checks: Checks, tree: SceneTree) -> void:
	var source := WideSource.new()
	GubbinsFigures.register_source(&"items", source)
	var few := _overlay_of(_wide_ids(&"items", 2))
	var many := _overlay_of(_wide_ids(&"items", WIDE_ROWS))
	tree.root.add_child(few)
	tree.root.add_child(many)
	await Checks.frames(tree, WARM_UP_FRAMES)
	checks.expect_eq(many.get_row_count(), WIDE_ROWS, "the overlay of many rows shows them all")
	checks.expect(many.get_text_writes() > WIDE_ROWS, "the overlay of many rows writes its changing values (%d texts)"
			% many.get_text_writes())
	checks.expect_eq(many.get_draw_item_count(), few.get_draw_item_count(),
			"%d rows draw with as many canvas items as 2 do" % WIDE_ROWS)
	checks.expect(many.get_draw_item_count() < WIDE_ROWS, "%d rows draw with fewer canvas items than rows (%d)"
			% [WIDE_ROWS, many.get_draw_item_count()])
	few.free()
	many.free()
	GubbinsFigures.unregister_source(&"items")


## A panel and an overlay of changing values, scaled to other sizes and back, draw with as many canvas items as they
## did at first: every piece of text, the panel's footer values too, moves to the new size's glyph layer and leaves the
## old one, which is hidden and taken by the next size.
func _check_restyle(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	source.changing = true
	var boards := _show_boards(tree, &"restyle", source)
	await Checks.frames(tree, WARM_UP_FRAMES)
	var built: Array[int] = []
	for board in boards:
		built.append(board.get_draw_item_count())
	for scale: float in RESTYLE_SCALES:
		for board in boards:
			board.set_ui_scale(scale)
		# One frame, well inside the footer's once-a-second rewrite: a restyle must move every piece of text at once.
		await Checks.frames(tree, 1)
	for index in boards.size():
		checks.expect_eq(boards[index].get_draw_item_count(), built[index], "a %s restyled to %s and back draws "
				% [boards[index].get_class(), str(RESTYLE_SCALES)] + "with the canvas items it did at first")
	_hide_boards(boards, &"restyle")


## A still overlay writes every text again when the glyph cache of its font is cleared: the glyphs that it kept are gone.
func _check_cleared_font(checks: Checks, tree: SceneTree) -> void:
	var boards := _show_boards(tree, &"cleared", TestSource.new())
	var overlay := boards[1]
	await Checks.frames(tree, WARM_UP_FRAMES)
	var writes := overlay.get_text_writes()
	# The boards write in a variation of the suite's own font file.
	var font := GubbinsHost.get_installed().suite_theme().get_font(&"font", &"GubbinsBoard") as FontVariation
	(font.base_font as FontFile).clear_cache()
	await Checks.frames(tree, 2)
	checks.expect(overlay.get_text_writes() >= writes + 2 * overlay.get_row_count(), "an overlay writes its texts again "
			+ "after its font's glyphs went (%d texts, then %d)" % [writes, overlay.get_text_writes()])
	_hide_boards(boards, &"cleared")


## An overlay in a multichannel signed distance field font, whose glyphs only the text server can draw: every row's
## label and value falls back to an item of its own, and the rows are still shown and written.
func _check_msdf_fallback(checks: Checks, tree: SceneTree) -> void:
	var source := WideSource.new()
	GubbinsFigures.register_source(&"msdf", source)
	var overlay := _overlay_of(_wide_ids(&"msdf", 4))
	# The engine's own font, as MSDF: a copy, so every other board keeps the plain one; for the labels, the headings
	# and the figures alike.
	var font: FontFile = ThemeDB.fallback_font.duplicate()
	font.multichannel_signed_distance_field = true
	var host_before := GubbinsHost.get_installed()
	GubbinsHost.install(GubbinsHost.new())
	for role: StringName in [&"font", &"heading_font", &"figure_font"]:
		GubbinsHost.get_installed().suite_theme().set_font(role, &"GubbinsBoard", font)
	tree.root.add_child(overlay)
	await Checks.frames(tree, WARM_UP_FRAMES)
	var writes := overlay.get_text_writes()
	await Checks.frames(tree, WARM_UP_FRAMES)
	checks.expect_eq(overlay.get_row_count(), 4, "an MSDF overlay shows its rows")
	checks.expect(overlay.get_text_writes() > writes, "an MSDF overlay writes its changing values")
	# The background, and an item for each row's label and value.
	checks.expect(overlay.get_draw_item_count() >= 1 + 4 * 2, "an MSDF overlay draws its text in items of its own "
			+ "(%d items)" % overlay.get_draw_item_count())
	overlay.free()
	GubbinsHost.install(host_before)
	GubbinsFigures.unregister_source(&"msdf")


## No text widens a panel that the game sized: a footer's label that a host translates to a long sentence is cut beside
## the two costs, and the panel still holds both of them at any scale.
func _check_footer_fits(checks: Checks, tree: SceneTree) -> void:
	GubbinsHost.install(LongFooterHost.new())
	var panel := GubbinsPanelView.new()
	panel.ui_scale = 1.5
	tree.root.add_child(panel)
	await Checks.frames(tree, 2)
	var size := roundi(panel.get_theme_font_size(&"font_size") * panel.ui_scale)
	var font := panel.get_theme_font(&"font")
	var label := font.get_string_size(LONG_FOOTER, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x
	var cost := font.get_string_size(FOOTER_COST, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x
	var minimum := panel.get_combined_minimum_size().x
	checks.expect(minimum > cost * 2.0, "a panel holds both costs of its footer (%.0f px; a cost %.0f px)" % [minimum, cost])
	checks.expect(minimum < label + cost * 2.0, "a long footer does not widen the panel (%.0f px; label %.0f px)" %
			[minimum, label])
	panel.size = Vector2(minimum, 600.0)
	await Checks.frames(tree, 2)
	var told := false
	for y in range(0, int(panel.size.y), 4):
		told = told or panel.get_tooltip(Vector2(panel.size.x * 0.5, y)).begins_with(LONG_FOOTER)
	checks.expect(told, "the tooltip of a cut footer tells its label whole")
	panel.free()
	GubbinsHost.install(null)


## The footer never shows a worst cost below the mean, and no cost before one was measured.
func _check_footer_costs(checks: Checks, tree: SceneTree) -> void:
	var panel := GubbinsPanelView.new()
	tree.root.add_child(panel)
	await tree.process_frame
	var first := panel.get_shown_costs_usec()
	checks.expect(is_nan(first[0]) and is_nan(first[1]), "the footer of a new panel shows that it measured no cost (%s)" % [first])
	var wrong := PackedFloat64Array()
	var until := Time.get_ticks_msec() + FOOTER_WATCHED_MSEC
	while Time.get_ticks_msec() < until:
		await tree.process_frame
		var costs := panel.get_shown_costs_usec()
		if costs[1] < costs[0]:
			wrong = costs
	checks.expect(wrong.is_empty(), "the worst cost in the footer is never below the mean (%s)" % [wrong])
	checks.expect(panel.get_shown_costs_usec()[1] > 0.0, "and the footer shows a cost in the end")
	panel.free()


## The first `count` row ids of a `WideSource` registered as `key`.
func _wide_ids(key: StringName, count: int) -> PackedStringArray:
	var ids := PackedStringArray()
	for index in count:
		ids.append("%s/row_%d" % [key, index])
	return ids


func _check_switched_off(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsModules.is_enabled("redline"), "Redline is switched off")
	var probes := GubbinsProbes.new()
	var source := TestSource.new()
	GubbinsFigures.register_source(&"off", source)
	var panel := GubbinsPanelView.new()
	panel.probes = probes
	var overlay := _overlay_of(PackedStringArray(["fps", "off/first"]))
	overlay.probes = probes
	var before := Checks.frame_connections(tree)
	tree.root.add_child(panel)
	tree.root.add_child(overlay)
	await Checks.frames(tree, 4)
	for board: GubbinsBoard in [panel, overlay]:
		checks.expect(not board.is_active(), "%s does not work while Redline is off" % board.get_class())
		checks.expect(not board.is_processing(), "%s does not process while Redline is off" % board.get_class())
		checks.expect_eq(board.get_row_count(), 0, "%s builds no row while Redline is off" % board.get_class())
	checks.expect(not probes.is_any_on(), "no probe is on while Redline is off")
	checks.expect_eq(source.samples, 0, "no source is sampled while Redline is off")
	checks.expect_eq(Checks.frame_connections(tree), before, "nothing connects to a frame signal")
	panel.free()
	overlay.free()
	GubbinsFigures.unregister_source(&"off")


## A shown panel's graphs scroll between their draws: each holds some of its newest samples back and moves into them a
## frame at a time, not by every sample since its last draw at once. A panel hidden and shown again starts its graphs
## afresh, so the frames it was hidden do not grow their lag.
func _check_graph_scroll(checks: Checks, tree: SceneTree) -> void:
	var max_fps := Engine.max_fps
	Engine.max_fps = SCROLL_FPS
	var panel := GubbinsPanelView.new()
	panel.size = Vector2(420, 1200)
	tree.root.add_child(panel)
	await Checks.frames(tree, WARM_UP_FRAMES)
	var scrolls := panel.get_graph_scrolls()
	checks.expect(scrolls.size() >= 2, "the shown Overview shows a graph")
	var seen := {}
	for frame in SCROLL_FRAMES:
		await tree.process_frame
		scrolls = panel.get_graph_scrolls()
		if scrolls.size() >= 2:
			seen[scrolls[1]] = true
	var lag := scrolls[0] if scrolls.size() >= 2 else 0
	checks.expect(lag > 0, "a shown graph holds samples back to scroll into (lag %d)" % lag)
	checks.expect(seen.size() >= 3, "a shown graph scrolls between its draws (%d scroll steps seen)" % seen.size())
	panel.visible = false
	await Checks.frames(tree, SCROLL_HIDDEN_FRAMES)
	panel.visible = true
	await Checks.frames(tree, SCROLL_FRAMES)
	scrolls = panel.get_graph_scrolls()
	var shown_lag := scrolls[0] if scrolls.size() >= 2 else -1
	checks.expect(shown_lag >= 0 and shown_lag < SCROLL_HIDDEN_FRAMES / 2, "a graph shown again does not grow its "
			+ "lag by the frames it was hidden (%d before, %d after)" % [lag, shown_lag])

	# With reduced motion a graph steps once a draw: it holds nothing back and never scrolls.
	var reduced := GubbinsHost.new()
	reduced.motion = GubbinsHost.MOTION_REDUCED
	GubbinsHost.install(reduced)
	await Checks.frames(tree, SCROLL_FRAMES)
	scrolls = panel.get_graph_scrolls()
	checks.expect(scrolls.size() >= 2 and scrolls[0] == 0 and scrolls[1] == 0,
			"with reduced motion a graph holds no samples back (%s)" % [scrolls])
	GubbinsHost.install(null)
	panel.free()
	Engine.max_fps = max_fps


## A value within its budget is drawn in the text colour, as plain news, not in a colour of its own; past its budget,
## in the bad colour. The budget is the host's, so a host that changes it recolours the value.
func _check_value_colours(checks: Checks, tree: SceneTree) -> void:
	var host := BudgetHost.new()
	host.budget = 1.0e-6
	GubbinsHost.install(host)
	var overlay := _overlay_of(PackedStringArray(["frame.mean"]))
	tree.root.add_child(overlay)
	await _wait_seconds(tree, READ_SECONDS)
	checks.expect_eq(overlay.get_value_colour(0), host.colour(&"bad"), "a frame past its budget is drawn in the bad "
			+ "colour")
	host.budget = 1.0e9
	host.notify_changed()
	await _wait_seconds(tree, READ_SECONDS)
	checks.expect_eq(overlay.get_value_colour(0), host.colour(&"text"), "a frame well within its budget is drawn in "
			+ "the text colour, not the good colour")
	overlay.free()
	GubbinsHost.install(null)


## Each word that names a curve is drawn in the colour of that curve, in each palette and after a change of the palette.
func _check_curve_words(checks: Checks, tree: SceneTree) -> void:
	var host := GubbinsHost.new()
	GubbinsHost.install(host)
	var overlay := _overlay_of(PackedStringArray(["summary.frame", "graph.frame", "graph.work", "graph.parts", "physics.mean",
			"process.mean", "draw.mean", "frame.mean", "frame.worst"]))
	tree.root.add_child(overlay)
	for scheme: int in [GubbinsHost.SCHEME_DARK, GubbinsHost.SCHEME_LIGHT, GubbinsHost.SCHEME_HIGH_CONTRAST]:
		host.colour_scheme = scheme
		await Checks.frames(tree, 2)
		var curves := overlay.get_curve_colours()
		var budget := Color(curves[3], 1.0)
		var named := [
			{"Physics": curves[0], "Process": curves[1], "Draw": curves[2], "Budget": budget},
			{"Frame time": curves[0]},
			{"Work": curves[0]},
			{"Physics": curves[0], "Process": curves[1], "Draw": curves[2]},
			{"Physics mean": curves[0]},
			{"Process mean": curves[1]},
			{"Draw mean": curves[2]},
			{"Frame mean": host.colour(&"mean")},
			{"Frame worst": host.colour(&"worst")},
		]
		for row in named.size():
			checks.expect_eq(overlay.get_curve_words(row), named[row], "the words of row %d have the colours of their curves in palette %d" %
					[row, scheme])
	overlay.free()
	GubbinsHost.install(null)


## The words of the panel's own cost have the colours that the mean and the worst of a frame have, in each palette.
func _check_cost_words(checks: Checks, tree: SceneTree) -> void:
	var host := GubbinsHost.new()
	GubbinsHost.install(host)
	var panel := GubbinsPanelView.new()
	panel.size = Vector2(480.0, 600.0)
	tree.root.add_child(panel)
	for scheme: int in [GubbinsHost.SCHEME_DARK, GubbinsHost.SCHEME_LIGHT, GubbinsHost.SCHEME_HIGH_CONTRAST]:
		host.colour_scheme = scheme
		await Checks.frames(tree, 2)
		checks.expect_eq(panel.get_cost_words(), {"mean": host.colour(&"mean"), "worst": host.colour(&"worst")},
				"the words of the panel's cost have their colours in palette %d" % scheme)
	panel.free()
	GubbinsHost.install(null)


## A board eases in as it is shown and then moves no more; hidden, it stops every tween at once (a hidden board does no
## work); shown again a moment after it was hidden (a toggle hit twice), it appears with no motion.
func _check_open_motion(checks: Checks, tree: SceneTree) -> void:
	var full := GubbinsHost.new()
	full.motion = GubbinsHost.MOTION_FULL
	GubbinsHost.install(full)
	var overlay := _overlay_of(PackedStringArray(["fps"]))
	tree.root.add_child(overlay)
	checks.expect(overlay.is_moving(), "an overlay eases in as it is shown")
	await _settle([overlay], tree)
	checks.expect(await _stays_still(overlay, tree), "an overlay that has eased in runs no tween while idle")
	await _wait_seconds(tree, RETRIGGER_SECONDS)
	overlay.visible = false
	await _wait_seconds(tree, RETRIGGER_SECONDS)
	overlay.visible = true
	checks.expect(overlay.is_moving(), "an overlay shown again eases in again")
	overlay.visible = false
	checks.expect(not overlay.is_moving(), "an overlay hidden while it eases in stops every tween at once")
	overlay.visible = true
	checks.expect(not overlay.is_moving(), "an overlay shown again a moment after it was hidden appears at once")
	overlay.free()
	GubbinsHost.install(null)


## A tab change slides the indicator from the tab it leaves to the new one and fades the new rows in, then the panel
## moves no more; a change straight after another lands at once; with reduced motion the indicator jumps.
func _check_tab_motion(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	GubbinsFigures.register_source(&"tabs", source)
	var tabs: Array[GubbinsLayoutTab] = []
	for title: StringName in [&"First tab", &"Second tab"]:
		var tab := GubbinsLayoutTab.new()
		tab.title_key = title
		tab.items = PackedStringArray(["tabs/first", "tabs/second"])
		tabs.append(tab)
	var layout := GubbinsLayout.new()
	layout.tabs = tabs
	# Full motion, whatever the system's setting to reduce animation on the machine that runs the check.
	var full := GubbinsHost.new()
	full.motion = GubbinsHost.MOTION_FULL
	GubbinsHost.install(full)
	var panel := GubbinsPanelView.new()
	panel.layout = layout
	panel.size = Vector2(420, 320)
	tree.root.add_child(panel)
	await _settle([panel], tree)
	var first := panel.get_indicator_rect()
	checks.expect(first.size.x > 0.0, "the selected tab has its indicator")

	panel.current_tab = 1
	checks.expect(panel.is_moving(), "a tab change eases")
	checks.expect(panel.get_indicator_rect().is_equal_approx(first), "the indicator starts from the tab it leaves")
	await _settle([panel], tree)
	var second := panel.get_indicator_rect()
	checks.expect(second.position.x > first.position.x, "the indicator ends under the new tab")
	checks.expect(await _stays_still(panel, tree), "a panel whose tab change has landed runs no tween")
	checks.expect(panel.get_indicator_rect().is_equal_approx(second), "a landed indicator stays under its tab")

	await _wait_seconds(tree, RETRIGGER_SECONDS)
	panel.current_tab = 0
	panel.current_tab = 1
	checks.expect(panel.get_indicator_rect().is_equal_approx(second), "a tab change straight after another lands at "
			+ "once")

	await _settle([panel], tree)
	await _wait_seconds(tree, RETRIGGER_SECONDS)
	var reduced := GubbinsHost.new()
	reduced.motion = GubbinsHost.MOTION_REDUCED
	GubbinsHost.install(reduced)
	panel.current_tab = 0
	checks.expect(panel.get_indicator_rect().is_equal_approx(first), "with reduced motion the indicator jumps to its "
			+ "tab")
	GubbinsHost.install(null)
	panel.free()
	GubbinsFigures.unregister_source(&"tabs")
