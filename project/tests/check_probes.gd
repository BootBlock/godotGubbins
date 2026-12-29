## The probes and the sampler: a held sampler times frames, and once its last holder lets go nothing of it is connected
## to a frame signal (zero work while hidden). Render-time measurement follows its holders per viewport.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const FRAMES_TO_TIME := 8
## How long each planted `_process` takes at least, in milliseconds.
const BUSY_MS := 3.0


func run(checks: Checks, tree: SceneTree) -> void:
	await _check_sampler(checks, tree)
	await _check_process_part(checks, tree)
	_check_marks(checks)
	_check_render_time(checks, tree)
	checks.expect(GubbinsProbes.get_shared() == GubbinsProbes.get_shared(), "the game has one shared set of probes")


func _check_sampler(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var before := Checks.frame_connections(tree)
	var sampler := probes.acquire_sampler()
	var second := probes.acquire_sampler()
	checks.expect(sampler == second, "every holder gets the one sampler")
	checks.expect(sampler.is_running() and probes.is_sampler_on(), "a held sampler runs")
	var revision := probes.get_revision()
	var run := GubbinsRunStats.new()
	sampler.attach_run(GubbinsSampler.PART_FRAME, run)
	await Checks.frames(tree, FRAMES_TO_TIME + 1)
	checks.expect(sampler.get_frames_timed() >= FRAMES_TO_TIME - 1, "a held sampler times each frame (%d timed)" %
			sampler.get_frames_timed())
	checks.expect_eq(run.count(), sampler.get_frames_timed(), "an attached run gets every frame timed")
	checks.expect(sampler.get_mean(GubbinsSampler.PART_FRAME) > 0.0, "the frames take time")
	checks.expect_eq(sampler.get_history(GubbinsSampler.PART_FRAME).size(), sampler.get_frames_timed(),
			"the history holds each frame timed")

	probes.release_sampler()
	checks.expect(sampler.is_running(), "a sampler with a holder left keeps running")
	checks.expect_eq(probes.get_revision(), revision, "a release that leaves a holder turns nothing off")
	probes.release_sampler()
	checks.expect(not sampler.is_running() and not probes.is_sampler_on(), "the last release stops the sampler")
	checks.expect(probes.get_revision() > revision, "turning the sampler off moves the revision")
	checks.expect_eq(Checks.frame_connections(tree), before, "a released sampler leaves no frame signal connected")
	checks.expect_eq(sampler.get_frames_timed(), 0, "a released sampler forgets its frames")
	var timed := run.count()
	await Checks.frames(tree, 3)
	checks.expect_eq(run.count(), timed, "a released sampler times nothing more")
	checks.expect(not probes.is_any_on(), "no probe is left on")


## A script's time is in the process part, also here, where a headless engine draws nothing.
func _check_process_part(checks: Checks, tree: SceneTree) -> void:
	var script := GDScript.new()
	script.source_code = "extends Node\nfunc _process(_delta: float) -> void:\n\tOS.delay_usec(%d)\n" % int(BUSY_MS * 1000.0)
	script.reload()
	var busy := Node.new()
	busy.set_script(script)
	tree.root.add_child(busy)
	var probes := GubbinsProbes.new()
	var sampler := probes.acquire_sampler()
	await Checks.frames(tree, FRAMES_TO_TIME)
	var process := sampler.get_mean(GubbinsSampler.PART_PROCESS)
	var work := sampler.get_mean(GubbinsSampler.PART_WORK)
	var frame := sampler.get_mean(GubbinsSampler.PART_FRAME)
	checks.expect(process >= BUSY_MS, "the process part has a script's time (%.2f of %.2f ms)" % [process, BUSY_MS])
	checks.expect(work >= process and work <= frame, "the work has the process part and is within the frame (%.2f, %.2f ms)" % [work, frame])
	probes.release_sampler()
	busy.free()


func _check_marks(checks: Checks) -> void:
	var probes := GubbinsProbes.new()
	var sampler := probes.acquire_sampler()
	probes.release_sampler()
	sampler.mark(GubbinsSampler.MARK_PROCESS, 1_000)
	sampler.mark(GubbinsSampler.MARK_PRE_DRAW, 3_000)
	sampler.mark(GubbinsSampler.MARK_POST_DRAW, 4_500)
	sampler.mark(GubbinsSampler.MARK_PHYSICS, 6_000)
	sampler.mark(GubbinsSampler.MARK_PROCESS, 8_000)
	checks.expect_near(sampler.get_last(GubbinsSampler.PART_FRAME), 7.0, 0.0001, "a frame from mark to mark")
	checks.expect_near(sampler.get_last(GubbinsSampler.PART_WORK), 5.5, 0.0001, "its work is its parts")
	checks.expect_near(sampler.get_worst(GubbinsSampler.PART_DRAW), 1.5, 0.0001, "its draw is in the window")


func _check_render_time(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var viewport := tree.root.get_viewport_rid()
	probes.acquire_render_time(viewport)
	probes.acquire_render_time(viewport)
	checks.expect(probes.is_render_time_on(viewport), "a held viewport's render time is measured")
	checks.expect_eq(probes.get_render_time_viewport_count(), 1, "one viewport is measured")
	probes.release_render_time(viewport)
	checks.expect(probes.is_render_time_on(viewport), "a second holder keeps it measured")
	probes.release_render_time(viewport)
	checks.expect(not probes.is_render_time_on(viewport), "the last release stops measuring it")
	checks.expect(not probes.is_any_on(), "no probe is left on")
