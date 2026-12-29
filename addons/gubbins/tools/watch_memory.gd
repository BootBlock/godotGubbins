## Plays a scene, reads the memory at even steps of the game's time, and says whether it is level or grows, and what grows.
##
## godot --headless --fixed-fps 60 --path <project> --script res://addons/gubbins/tools/watch_memory.gd -- <scene> <seconds>
##
## With --fixed-fps the game's time passes as fast as the computer can run the frames. Without it, a second takes a second.
## The first half may load and fill caches. The verdict is over the second half. The program ends with 0 for level, 1 when
## something grows, 2 when it is not known and 3 when it could not measure.
##
## To find the lists, it reads each variable of the game's scripts three times, so a getter of the game runs then.
extends SceneTree

enum Verdict { LEVEL, GROWS, NOT_KNOWN, NOT_MEASURED }

const VERDICTS: Array[String] = ["level", "GROWS", "not known: it rose once"]
## Each figure: its name, its monitor, and a rise of the second half that says nothing.
const FIGURES := [
	["memory", Performance.MEMORY_STATIC, 65_536.0],
	["video memory", Performance.RENDER_VIDEO_MEM_USED, 65_536.0],
	["objects", Performance.OBJECT_COUNT, 2.0],
	["resources", Performance.OBJECT_RESOURCE_COUNT, 2.0],
	["nodes", Performance.OBJECT_NODE_COUNT, 2.0],
	["lost nodes", Performance.OBJECT_ORPHAN_NODE_COUNT, 2.0],
]
const BYTES := 2
## The smallest value of each window counts, so that what comes and goes is not growth.
const WINDOWS := 6
const SAMPLES_A_WINDOW := 10
const SAMPLES := WINDOWS * SAMPLES_A_WINDOW
const LEAST_SECONDS := 6.0
const MOST_PRINTED := 10

const Holders := preload("res://addons/gubbins/tools/memory_holders.gd")

var _samples: Array[PackedFloat64Array] = []
## What this script itself holds, which is no part of the game.
var _own := PackedFloat64Array()
var _scene := ""
var _seconds := 0.0
var _is_over := false


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var arguments := OS.get_cmdline_user_args()
	if arguments.size() < 2 or not arguments[1].is_valid_float() or float(arguments[1]) < LEAST_SECONDS:
		_fail("give the scene and the seconds, %d or more, such as: -- res://main.tscn 300" % LEAST_SECONDS)
		return
	_scene = arguments[0]
	_seconds = float(arguments[1])
	if change_scene_to_file(_scene) != OK:
		_fail("the scene did not load")
		return
	_own.resize(FIGURES.size())
	for figure in FIGURES:
		var values := PackedFloat64Array()
		values.resize(SAMPLES)
		_samples.append(values)
	var began := Time.get_ticks_msec()
	var holders := Holders.new()
	var half := {}
	var later := {}
	for sample in SAMPLES:
		await create_timer(_seconds / SAMPLES, true, false, true).timeout
		for index in FIGURES.size():
			_samples[index][sample] = Performance.get_monitor(FIGURES[index][1]) - _own[index]
		# Halfway, and after three quarters.
		if sample == SAMPLES / 2 - 1:
			half = _held_by(holders)
		elif sample == SAMPLES * 3 / 4 - 1:
			later = _held_by(holders)
	var end := holders.read(root)
	print("%s: %s of the game in %s" % [_scene, _time(_seconds), _time((Time.get_ticks_msec() - began) / 1000.0)])
	var verdict := _print_figures()
	var grew := _print_lost(half, end)
	grew = _print_lists(half, later, end) or grew
	if grew:
		verdict = Verdict.GROWS
	if holders.was_cut:
		print("A list or an object with very much in it was not read to its end.")
	print("verdict: ", VERDICTS[verdict])
	if verdict != Verdict.LEVEL:
		print("This is what %s of the game showed. A cache that still fills looks like a leak until it is full. Watch longer to tell them apart." % _time(_seconds))
	_is_over = true
	quit(verdict)


## What the game holds now. What the answer takes is no part of the game's memory.
func _held_by(holders: Holders) -> Dictionary:
	var before := FIGURES.map(func(figure: Array) -> float: return Performance.get_monitor(figure[1]))
	var held := holders.read(root)
	for index in FIGURES.size():
		_own[index] += Performance.get_monitor(FIGURES[index][1]) - before[index]
	return held


func _print_figures() -> Verdict:
	var worst := Verdict.LEVEL
	for index in FIGURES.size():
		var values := _samples[index]
		if values[0] == 0.0 and values[SAMPLES - 1] == 0.0 and values.count(0.0) == SAMPLES:
			if FIGURES[index][1] == Performance.MEMORY_STATIC:
				print("memory: not known, because only the editor's program counts it")
			continue
		var lows := PackedFloat64Array()
		for window in WINDOWS:
			var part := values.slice(window * SAMPLES_A_WINDOW, (window + 1) * SAMPLES_A_WINDOW)
			part.sort()
			lows.append(part[0])
		var rises := 0
		for window in range(WINDOWS / 2, WINDOWS):
			rises += int(lows[window] > lows[window - 1])
		var rise := lows[WINDOWS - 1] - lows[WINDOWS / 2 - 1]
		var verdict := Verdict.LEVEL
		if rise > FIGURES[index][2]:
			verdict = Verdict.GROWS if rises >= 2 else Verdict.NOT_KNOWN
		var shown := PackedStringArray()
		for low in lows:
			shown.append(_amount(index, low))
		var rate := ""
		if verdict != Verdict.LEVEL:
			rate = ", %s a minute" % _amount(index, rise * 60.0 / (_seconds / 2.0), true)
		print("%s: %s: %s%s" % [FIGURES[index][0], ", ".join(shown), VERDICTS[verdict], rate])
		if verdict == Verdict.GROWS or worst == Verdict.LEVEL:
			worst = verdict
	return worst


## The kinds of nodes outside the tree of which there are more now than halfway.
func _print_lost(half: Dictionary, end: Dictionary) -> bool:
	var grew := false
	for kind: String in end[Holders.LOST]:
		var before: int = half[Holders.LOST].get(kind, 0)
		var now: int = end[Holders.LOST][kind]
		if now - before > 2:
			grew = true
			print("lost nodes of %s: %d, then %d" % [kind, before, now])
	return grew


## The lists that had more in them at each look. Lists of the same variable of the same script are one line.
func _print_lists(half: Dictionary, later: Dictionary, end: Dictionary) -> bool:
	var grew := {}
	for place: String in end[Holders.LISTS]:
		var now: Array = end[Holders.LISTS][place]
		var first: Array = half[Holders.LISTS].get(place, [0])
		var second: Array = later[Holders.LISTS].get(place, [0])
		if first[0] < second[0] and second[0] < now[0]:
			grew.get_or_add(now[1], []).append([now[0] - first[0], first[0], now[0], place])
	var kinds := grew.keys()
	for kind: String in kinds:
		grew[kind].sort_custom(func(one: Array, other: Array) -> bool: return one[0] > other[0])
	kinds.sort_custom(func(one: String, other: String) -> bool: return grew[one][0][0] > grew[other][0][0])
	for kind: String in kinds.slice(0, MOST_PRINTED):
		var most: Array = grew[kind][0]
		var more := "" if grew[kind].size() == 1 else ", and %d more such lists" % (grew[kind].size() - 1)
		print("%s: %d, then %d (%s)%s" % [kind, most[1], most[2], most[3], more])
	if kinds.size() > MOST_PRINTED:
		print("and %d more lists that grow" % (kinds.size() - MOST_PRINTED))
	return not grew.is_empty()


func _amount(index: int, value: float, has_sign := false) -> String:
	var sign := "+" if has_sign else ""
	return sign + (String.humanize_size(int(value)) if index < BYTES else str(roundi(value)))


func _time(seconds: float) -> String:
	return "%.0f s" % seconds


func _fail(message: String) -> void:
	printerr("watch_memory: ", message)
	_is_over = true
	quit(Verdict.NOT_MEASURED)


func _finalize() -> void:
	if not _is_over:
		_fail("the game ended itself before %s were over" % _time(_seconds))
