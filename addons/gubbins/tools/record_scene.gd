## Plays a scene, records each frame, and prints where the time went: the parts of a frame, your cost scopes, and the longest frames.
##
## godot --headless --path <project> --script res://addons/gubbins/tools/record_scene.gd -- <scene> <seconds> [<seconds to wait first>]
##
## It waits 1 s first, or as long as you say, so that loading is not recorded.
extends SceneTree

const FOLDER := "user://gubbins/captures/"
const PARTS: Array[String] = ["frame", "work", "physics", "process", "draw"]
## Room for this many frames a second. A run that draws more ends early, and says so.
const FRAMES_A_SECOND := 250
## The same for the runs of scopes, on all threads. Each takes 48 bytes.
const SCOPES_A_SECOND := 100_000
const LONGEST := 3
const SCOPES_OF_A_FRAME := 3


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var arguments := OS.get_cmdline_user_args()
	if arguments.size() < 2 or not arguments[1].is_valid_float():
		_fail("give the scene and the seconds, such as: -- res://main.tscn 10")
		return
	if change_scene_to_file(arguments[0]) != OK:
		quit(1)
		return
	await create_timer(float(arguments[2]) if arguments.size() > 2 else 1.0).timeout
	var seconds := float(arguments[1])
	var capture := GubbinsCapture.new()
	capture.max_frames = maxi(capture.max_frames, ceili(seconds * FRAMES_A_SECOND))
	capture.max_spans = maxi(capture.max_spans, ceili(seconds * SCOPES_A_SECOND))
	if not capture.start():
		_fail("the recording did not start. Is gubbins/modules/capture/enabled off?")
		return
	await create_timer(seconds).timeout
	capture.stop()
	var writer := GubbinsCaptureWriter.new()
	if writer.write(capture).is_empty():
		_fail("no frame was recorded")
		return
	var written: Array = await writer.written
	if written[1] != OK:
		_fail("the files could not be written: " + error_string(written[1]))
		return
	print("files: ", written[0])
	print("folder: ", ProjectSettings.globalize_path(FOLDER).trim_suffix("/"))
	for file: String in written[0]:
		if file.ends_with(".json") and not file.ends_with(".trace.json"):
			_print_times(JSON.parse_string(FileAccess.get_file_as_string(FOLDER + file)), capture)
	quit()


func _print_times(recorded: Dictionary, capture: GubbinsCapture) -> void:
	var frames: Array = recorded["frames"]
	var is_whole := capture.get_stop_reason() == GubbinsCapture.STOP_ASKED
	print("frames: ", frames.size(), "" if is_whole else ". The room was full, so it ended early. Record fewer seconds, or fewer scopes")
	for part in PARTS:
		var times := frames.map(func(frame: Dictionary) -> float: return frame[part + "_ms"])
		print("%s: mean %.2f ms, worst %.2f ms" % [part, _sum(times) / times.size(), times.max()])
	for scope: String in recorded["scopes"]:
		var ran := frames.filter(func(frame: Dictionary) -> bool: return frame["scopes"].has(scope))
		var times := ran.map(func(frame: Dictionary) -> float: return frame["scopes"][scope]["ms"])
		if times.is_empty():
			continue
		var text := "scope %s: ran in %d of %d frames: mean %.2f ms, worst %.2f ms, %d calls." % [scope, ran.size(), frames.size(),
				_sum(times) / ran.size(), times.max(), capture.get_scope_calls(scope)]
		if ran.size() < frames.size():
			text += " Over all frames %.2f ms." % (_sum(times) / frames.size())
		print(text)
	_print_longest(frames)


## The longest frames by their work, or by the time that they took over the usual frame. A frame rate cap hides a few
## milliseconds of work in the wait, and a load outside the measured parts shows only in the time of the whole frame.
func _print_longest(frames: Array) -> void:
	var usual := frames.map(func(frame: Dictionary) -> float: return frame["frame_ms"])
	usual.sort()
	var median: float = usual[usual.size() / 2]
	var begin := 0.0
	var ranked: Array[Dictionary] = []
	for frame: Dictionary in frames:
		ranked.append({"at": begin / 1000.0, "ms": maxf(frame["work_ms"], frame["frame_ms"] - median), "frame": frame})
		begin += frame["frame_ms"]
	ranked.sort_custom(func(one: Dictionary, other: Dictionary) -> bool: return one["ms"] > other["ms"])
	for one in ranked.slice(0, LONGEST):
		var frame: Dictionary = one["frame"]
		var text := "long frame at %.2f s: work %.2f ms of %.2f ms" % [one["at"], frame["work_ms"], frame["frame_ms"]]
		for part: String in ["physics", "process", "draw"]:
			text += ", %s %.2f" % [part, frame[part + "_ms"]]
		var scopes: Dictionary = frame["scopes"]
		var names := scopes.keys()
		names.sort_custom(func(first: String, second: String) -> bool: return scopes[first]["ms"] > scopes[second]["ms"])
		for scope: String in names.slice(0, SCOPES_OF_A_FRAME):
			text += ", scope %s %.2f" % [scope, scopes[scope]["ms"]]
		print(text)


func _fail(message: String) -> void:
	printerr("record_scene: ", message)
	quit(1)


func _sum(times: Array) -> float:
	return times.reduce(func(sum: float, time: float) -> float: return sum + time, 0.0)
