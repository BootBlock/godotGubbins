## Redline, the panel and the overlay. The regressions each check catches: a hidden or disabled board that still
## processes, holds a probe or polls a source (zero work while hidden); a shipped preset that names a figure no one
## knows; a board that shapes text when nothing it shows changed; a board that allocates while its values hold still,
## or grows over a soak of changing values; a board that refreshes a due group's rows all in one frame (the burst that
## broke the peak target) or skips one of them; pins the overlay does not follow; and two boards that hide a source
## under each other.
## Run with `-- --redline-off` (and `gubbins/modules/redline/enabled=false` in override.cfg) to check the switched-off
## module instead: then every board must do nothing at all.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const PRESETS := ["res://addons/gubbins/layouts/full.tres", "res://addons/gubbins/layouts/compact.tres"]
const DEFAULT_PINS := "res://addons/gubbins/layouts/default_pins.tres"
## Long enough for the engine's own one-off caches (the font's glyph pages) to settle before a window measures.
const WARM_UP_FRAMES := 120
const STILL_FRAMES := 600
const SOAK_FRAMES := 600
## A soak may hold one more text a row than it started with, never a growing amount.
const SOAK_GROWTH_BYTES := 4096
## The wide source's rows and rate: few dues, many rows each, so a burst would show.
const WIDE_ROWS := 12
const WIDE_RATE_HZ := 4.0
## Long enough for several dues at any frame rate.
const SPREAD_SECONDS := 1.5


## A source of two rows: constant values, or values that change every sample.
class TestSource extends GubbinsSource:
	var changing := false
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
		return 60.0

	func _sample(_now_usec: int) -> PackedFloat64Array:
		samples += 1
		if changing:
			return PackedFloat64Array([float(samples) * 0.37, float(samples * 13)])
		return PackedFloat64Array([4.25, 1234.0])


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
	await _check_zero_while_hidden(checks, tree)
	await _check_shared_source(checks, tree)
	await _check_still_overlay(checks, tree)
	await _check_soak(checks, tree)
	await _check_spread(checks, tree)
	await _check_pins(checks, tree)


func _frames(tree: SceneTree, count: int) -> void:
	for frame in count:
		await tree.process_frame


## Waits a frame, then `count` more, and answers what moved over those `count`: the first frame (from 1) at which the
## object count moved (0 when it held), and the change of the object count and of the engine's static memory. The
## baseline is taken inside this coroutine, after its first wait: a waiting coroutine is itself an object (its
## GDScriptFunctionState), so a baseline taken by its caller before the call would count it.
func _watch(tree: SceneTree, count: int) -> Dictionary:
	await tree.process_frame
	var objects := Performance.get_monitor(Performance.OBJECT_COUNT)
	var memory := OS.get_static_memory_usage()
	var moved_at := 0
	for frame in count:
		await tree.process_frame
		if moved_at == 0 and Performance.get_monitor(Performance.OBJECT_COUNT) != objects:
			moved_at = frame + 1
	return {
		"moved_at": moved_at,
		"objects": Performance.get_monitor(Performance.OBJECT_COUNT) - objects,
		"memory": OS.get_static_memory_usage() - memory,
	}


func _check_presets(checks: Checks) -> void:
	for path: String in PRESETS:
		var layout: GubbinsLayout = load(path)
		checks.expect(layout != null and not layout.tabs.is_empty(), "%s loads with tabs" % path)
		if layout == null:
			continue
		for tab: GubbinsLayoutTab in layout.tabs:
			for id in tab.items:
				checks.expect(GubbinsFigures.has(id), "%s names %s, a figure that exists" % [path, id])
	var pins: GubbinsPins = load(DEFAULT_PINS)
	checks.expect(pins != null and pins.ids.size() == 8, "the shipped pins are eight figures")
	for id in pins.ids if pins != null else PackedStringArray():
		checks.expect(GubbinsFigures.has(id), "the shipped pins name %s, a figure that exists" % id)


func _check_zero_while_hidden(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var panel := GubbinsPanelView.new()
	panel.probes = probes
	panel.visible = false
	panel.size = Vector2(420, 640)
	tree.root.add_child(panel)
	await _frames(tree, 2)
	checks.expect(not panel.is_active(), "a hidden panel is not active")
	checks.expect(not panel.is_processing(), "a hidden panel does not process")
	checks.expect(not probes.is_any_on(), "a hidden panel holds no probe")

	panel.visible = true
	await _frames(tree, 2)
	checks.expect(panel.is_active() and panel.is_processing(), "a shown panel works")
	checks.expect(probes.is_sampler_on(), "a shown Overview holds the sampler")
	checks.expect_eq(probes.get_render_time_viewport_count(), 1, "a shown Overview measures its viewport's GPU time")
	checks.expect(panel.get_row_count() > 0, "a shown panel shows rows")
	checks.expect(panel.get_tab_count() >= 2, "the default layout has its tabs")

	panel.visible = false
	await _frames(tree, 2)
	checks.expect(not panel.is_processing(), "a panel hidden again does not process")
	checks.expect(not probes.is_any_on(), "a panel hidden again holds no probe")

	panel.visible = true
	await _frames(tree, 1)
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
	await _frames(tree, 2)
	checks.expect(source.is_shown(), "a source two overlays show is shown")
	second.visible = false
	await _frames(tree, 1)
	checks.expect(source.is_shown(), "one overlay hidden does not hide the source the other shows")
	first.visible = false
	await _frames(tree, 1)
	checks.expect(not source.is_shown(), "the last overlay hidden hides the source")
	var sampled := source.samples
	await _frames(tree, 4)
	checks.expect_eq(source.samples, sampled, "a hidden source is never sampled")
	first.free()
	second.free()
	GubbinsFigures.unregister_source(&"shared")


## An overlay whose values hold still: after its first sample it shapes no text and allocates nothing.
func _check_still_overlay(checks: Checks, tree: SceneTree) -> void:
	var watched: Dictionary = await _watch_overlay(tree, &"still", TestSource.new(), STILL_FRAMES)
	var control: Dictionary = watched.control
	checks.expect_eq(watched.rows, 2, "the overlay shows its two pins")
	# The source asks to be sampled 60 times a second: at least half of that over the window, whatever the frame rate.
	var expected: float = watched.seconds * 60.0 * 0.5
	checks.expect(watched.samples >= expected, "the source was sampled at its rate while shown (%d, %d expected)"
			% [watched.samples, expected])
	checks.expect_eq(watched.texts, 0, "values that hold still shape no text")
	checks.expect_eq(watched.objects, control.objects, "values that hold still make no object (control window: %s; " %
			control + "the count first moved at frame %d)" % watched.moved_at)
	if OS.is_debug_build():
		checks.expect_eq(watched.memory, control.memory, "values that hold still allocate nothing beyond the control")


## An overlay whose values change every sample: it shapes each change, and its memory does not grow.
func _check_soak(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	source.changing = true
	var watched: Dictionary = await _watch_overlay(tree, &"soak", source, SOAK_FRAMES)
	var control: Dictionary = watched.control
	# Each sample changes both rows; a due that finds no new sample rewrites nothing.
	checks.expect(watched.texts >= watched.samples and watched.samples > 0,
			"changing values are written (%d texts for %d samples)" % [watched.texts, watched.samples])
	checks.expect_eq(watched.objects, control.objects, "a soak makes no lasting object (control window: %s)" % control)
	if OS.is_debug_build():
		var growth: int = watched.memory - control.memory
		checks.expect(growth <= SOAK_GROWTH_BYTES, "a soak of changing values does not grow (%d bytes beyond the control)"
				% growth)


## An overlay of many rows due a few times a second: each due's rows are spread over the frames to the next due (at
## most the share of a frame, plus one for a frame's jitter), and every row of every due is written.
func _check_spread(checks: Checks, tree: SceneTree) -> void:
	var source := WideSource.new()
	GubbinsFigures.register_source(&"wide", source)
	var ids := PackedStringArray()
	for index in WIDE_ROWS:
		ids.append("wide/row_%d" % index)
	var overlay := _overlay_of(ids)
	tree.root.add_child(overlay)
	await _frames(tree, WARM_UP_FRAMES)
	var samples := source.samples
	var first_writes := overlay.get_text_writes()
	var writes := first_writes
	var most := 0
	var started := Time.get_ticks_usec()
	var frames := 0
	while Time.get_ticks_usec() - started < SPREAD_SECONDS * 1_000_000.0:
		await tree.process_frame
		frames += 1
		var now := overlay.get_text_writes()
		most = maxi(most, now - writes)
		writes = now
	var seconds := (Time.get_ticks_usec() - started) / 1_000_000.0
	var dues := source.samples - samples
	var frames_a_due := maxf(1.0, floorf(frames / (seconds * WIDE_RATE_HZ)))
	var share := int(ceilf(WIDE_ROWS / frames_a_due)) + 1
	checks.expect_eq(overlay.get_row_count(), WIDE_ROWS, "the overlay shows every wide row")
	if frames_a_due >= 2.0:
		checks.expect(most <= share and most < WIDE_ROWS, "a due's rows are spread over its frames (%d in one frame, " %
				most + "at most %d expected at %.0f frames a due)" % [share, frames_a_due])
	# A due still being spread when the window ends has written only part of its rows, so one due is not counted.
	var written := writes - first_writes
	checks.expect(dues > 1 and written >= WIDE_ROWS * (dues - 1), "every row of every due is written (%d texts " %
			written + "for %d dues of %d rows)" % [dues, WIDE_ROWS])
	overlay.free()
	GubbinsFigures.unregister_source(&"wide")


## An overlay, not yet in the tree, that shows `ids` from pins of its own.
func _overlay_of(ids: PackedStringArray) -> GubbinsOverlay:
	var pins := GubbinsPins.new()
	pins.ids = ids
	var overlay := GubbinsOverlay.new()
	overlay.pins = pins
	return overlay


## Watches an overlay of `source`'s two rows (registered as `key`) for `count` frames after a warm-up, and answers that
## window (`_watch`) with the overlay's rows, the texts it wrote and the samples taken over it, the seconds it lasted,
## and a control window of the same length with no board (`control`), so what the harness and the engine do by
## themselves is not laid on the board.
func _watch_overlay(tree: SceneTree, key: StringName, source: TestSource, count: int) -> Dictionary:
	var control: Dictionary = await _watch(tree, count)
	GubbinsFigures.register_source(key, source)
	var overlay := _overlay_of(PackedStringArray([key + "/first", key + "/second"]))
	tree.root.add_child(overlay)
	await _frames(tree, WARM_UP_FRAMES)
	var rows := overlay.get_row_count()
	var writes := overlay.get_text_writes()
	var samples := source.samples
	var started := Time.get_ticks_usec()
	var watched: Dictionary = await _watch(tree, count)
	watched.seconds = (Time.get_ticks_usec() - started) / 1_000_000.0
	watched.rows = rows
	watched.texts = overlay.get_text_writes() - writes
	watched.samples = source.samples - samples
	watched.control = control
	overlay.free()
	GubbinsFigures.unregister_source(key)
	return watched


func _check_pins(checks: Checks, tree: SceneTree) -> void:
	var overlay := _overlay_of(PackedStringArray(["fps"]))
	var pins := overlay.pins
	tree.root.add_child(overlay)
	await _frames(tree, 2)
	checks.expect_eq(overlay.get_row_count(), 1, "the overlay shows its one pin")
	checks.expect(pins.toggle("draw_calls"), "toggling a new figure pins it")
	await _frames(tree, 1)
	checks.expect_eq(overlay.get_row_count(), 2, "the overlay follows a new pin")
	checks.expect(not pins.toggle("fps"), "toggling a pinned figure unpins it")
	await _frames(tree, 1)
	checks.expect_eq(overlay.get_row_count(), 1, "the overlay follows an unpin")
	overlay.free()


func _check_switched_off(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsModules.is_enabled("redline"), "Redline is switched off")
	var probes := GubbinsProbes.new()
	var source := TestSource.new()
	GubbinsFigures.register_source(&"off", source)
	var panel := GubbinsPanelView.new()
	panel.probes = probes
	var overlay := _overlay_of(PackedStringArray(["fps", "off/first"]))
	overlay.probes = probes
	var before := tree.process_frame.get_connections().size()
	tree.root.add_child(panel)
	tree.root.add_child(overlay)
	await _frames(tree, 4)
	for board: GubbinsBoard in [panel, overlay]:
		checks.expect(not board.is_active(), "%s does not work while Redline is off" % board.get_class())
		checks.expect(not board.is_processing(), "%s does not process while Redline is off" % board.get_class())
		checks.expect_eq(board.get_row_count(), 0, "%s builds no row while Redline is off" % board.get_class())
	checks.expect(not probes.is_any_on(), "no probe is on while Redline is off")
	checks.expect_eq(source.samples, 0, "no source is sampled while Redline is off")
	checks.expect_eq(tree.process_frame.get_connections().size(), before, "nothing connects to the frame")
	panel.free()
	overlay.free()
	GubbinsFigures.unregister_source(&"off")
