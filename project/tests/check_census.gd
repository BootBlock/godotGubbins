## The figures the core rule pack added: the census of the scene tree and the main view's settings. The regressions each
## check catches: a census that walks while unheld, or keeps walking (or keeps its counts) after its last holder lets
## go; a count that takes in a node it must not (one whose processing is off or disabled, a light without a shadow or
## hidden, a hidden VoxelGI) or misses one it must; a walk spread over frames whose counts differ from a whole walk's; a
## walk that counts a node of a subtree taken out of the tree while it is under way (a shadowed light out of the tree
## still says it is visible), or counts twice a node moved under a parent it has still to visit; a board or a diagnosis that does not hold the census while it shows or
## reads a count, or holds it after; an environment figure read from the wrong environment (a camera's own comes
## first); and 3D pixels not scaled by the view's 3D scale (set to a scale of the check's own, as headless it is 1).
##
## What headless cannot prove is proven elsewhere: every render pass reads 0 headless, so which pass each render info
## figure reads is checked by the windowed proof run (diagnose/run_proofs.gd), and the adapter names no kind headless,
## so the map from a GPU's kind to `gpu_integrated` is pinned natively (tests/native/test_adapter_kind.cpp). Here those
## figures are only read through a diagnosis and compared with the engine's own readings.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Proofs := preload("res://diagnose/proofs.gd")
const Ticker := preload("res://diagnose/ticker.gd")
const SECOND := 1_000_000
## Enough nodes that a held census needs several frames for one walk.
const MANY := 1500
## How long a held census is waited for, at most: past its first walk and a whole second one.
const WALK_SECONDS := 6.0
## The shadowed lights of the subtree a walk is in when it is taken out of the tree, queued behind its tickers.
const REMOVED_LIGHTS := 4
## The 3D resolution scale the view figures are read at: not 1, so a figure that leaves the scale out reads otherwise.
const SCALE_3D := 0.5
## Each counted figure and its census count.
const COUNTED := {
	"nodes_processing": GubbinsCensus.COUNT_PROCESSING,
	"nodes_physics_processing": GubbinsCensus.COUNT_PHYSICS_PROCESSING,
	"shadow_lights": GubbinsCensus.COUNT_SHADOW_LIGHTS,
	"voxel_gi": GubbinsCensus.COUNT_VOXEL_GI,
}


func run(checks: Checks, tree: SceneTree) -> void:
	await _check_census(checks, tree)
	await _check_walk_under_change(checks, tree)
	if not OS.get_cmdline_user_args().has("--redline-off"):
		await _check_board_holds(checks, tree)
	if OS.get_cmdline_user_args().has("--diagnose-off"):
		return
	await _check_through_diagnosis(checks, tree)
	_check_view_figures(checks, tree)


## A subtree of every kind of node the census tells apart, and what it adds to each count.
static func _counted_subtree() -> Array:
	var subtree := Node3D.new()
	var processing := Node.new()
	processing.set_process(true)
	subtree.add_child(processing)
	var physics := Node.new()
	physics.set_physics_process(true)
	subtree.add_child(physics)
	var both := Node.new()
	both.set_process(true)
	both.set_physics_process(true)
	subtree.add_child(both)
	var disabled := Node.new()
	disabled.set_process(true)
	disabled.process_mode = Node.PROCESS_MODE_DISABLED
	subtree.add_child(disabled)
	subtree.add_child(Node.new())
	var shadowed := OmniLight3D.new()
	shadowed.shadow_enabled = true
	subtree.add_child(shadowed)
	var hidden_shadowed := SpotLight3D.new()
	hidden_shadowed.shadow_enabled = true
	hidden_shadowed.visible = false
	subtree.add_child(hidden_shadowed)
	subtree.add_child(DirectionalLight3D.new())
	subtree.add_child(VoxelGI.new())
	var hidden_volume := VoxelGI.new()
	hidden_volume.visible = false
	subtree.add_child(hidden_volume)
	var expected := {
		GubbinsCensus.COUNT_PROCESSING: 3,
		GubbinsCensus.COUNT_PHYSICS_PROCESSING: 2,
		GubbinsCensus.COUNT_SHADOW_LIGHTS: 1,
		GubbinsCensus.COUNT_VOXEL_GI: 1,
	}
	return [subtree, expected]


## A node with `count` children whose process step runs, and no process step of its own.
static func _ticking_subtree(count: int) -> Node:
	var subtree := Node.new()
	for index in count:
		subtree.add_child(Ticker.new())
	return subtree


static func _counts(census: GubbinsCensus) -> Array[int]:
	var counts: Array[int] = []
	for count in GubbinsCensus.COUNT_MAX:
		counts.append(census.get_count(count))
	return counts


## Waits until `census` has ended `walks` more walks, or `seconds` have passed, and answers whether it did.
static func _walked(tree: SceneTree, census: GubbinsCensus, walks: int, seconds: float) -> bool:
	var target := census.get_walks() + walks
	var started := Time.get_ticks_usec()
	while census.get_walks() < target and Time.get_ticks_usec() - started < seconds * SECOND:
		await tree.process_frame
	return census.get_walks() >= target


func _check_census(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var connections := Checks.frame_connections(tree)
	checks.expect(not probes.is_census_on(), "a census is not held until acquired")
	var census := probes.acquire_census()
	checks.expect(probes.is_census_on() and probes.is_any_on() and census.is_running(), "an acquired census walks")
	checks.expect_eq(census.get_count(GubbinsCensus.COUNT_PROCESSING), -1, "a census has no count before a walk ends")
	checks.expect_eq(Checks.frame_connections(tree)[1], connections[1] + 1, "a held census follows the process frame")

	census.walk_now()
	var before := _counts(census)
	var made: Array = _counted_subtree()
	var subtree: Node = made[0]
	tree.root.add_child(subtree)
	census.walk_now()
	var after := _counts(census)
	for count: int in made[1]:
		checks.expect_eq(after[count] - before[count], made[1][count],
				"a walk counts what it must and nothing else (count %d)" % count)

	for index in MANY:
		subtree.add_child(Ticker.new())
	census.walk_now()
	var whole := _counts(census)
	checks.expect_eq(whole[GubbinsCensus.COUNT_PROCESSING] - after[GubbinsCensus.COUNT_PROCESSING], MANY,
			"each node processing is counted")
	checks.expect(await _walked(tree, census, 2, WALK_SECONDS), "a held census walks at its rate")
	checks.expect_eq(_counts(census), whole, "a walk spread over frames counts as a whole walk does")

	probes.release_census()
	await Checks.frames(tree, 2)
	checks.expect(not probes.is_census_on() and not probes.is_any_on() and not census.is_running(),
			"the last holder letting go stops the census")
	checks.expect_eq(census.get_count(GubbinsCensus.COUNT_PROCESSING), -1, "a stopped census forgets its counts")
	checks.expect_eq(Checks.frame_connections(tree), connections, "a stopped census leaves no frame signal connected")
	subtree.free()


## A walk spread over frames while the tree changes under it. The census walks the last child first, so a subtree added
## last is the first the walk enters: after its first frame some of the subtree's nodes are counted and the rest are
## still queued, by id.
func _check_walk_under_change(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var census := probes.acquire_census()
	census.walk_now()
	var base := census.get_count(GubbinsCensus.COUNT_PROCESSING)

	var base_lights := census.get_count(GubbinsCensus.COUNT_SHADOW_LIGHTS)

	# A subtree taken out of the tree (kept, not freed) while the walk has its nodes queued: its shadowed lights, its
	# first children, are visited after its tickers, so they are still queued when it goes.
	var removed := Node3D.new()
	for index in REMOVED_LIGHTS:
		var light := OmniLight3D.new()
		light.shadow_enabled = true
		removed.add_child(light)
	for index in MANY:
		removed.add_child(Ticker.new())
	tree.root.add_child(removed)
	var walks := census.get_walks()
	await tree.process_frame
	checks.expect_eq(census.get_walks(), walks, "a walk of the subtree is under way after one frame")
	tree.root.remove_child(removed)
	checks.expect(await _walked(tree, census, 1, WALK_SECONDS), "the walk over the removed subtree ends")
	checks.expect_eq(census.get_count(GubbinsCensus.COUNT_SHADOW_LIGHTS), base_lights,
			"a shadowed light taken out of the tree before the walk reached it is not counted")
	var counted := census.get_count(GubbinsCensus.COUNT_PROCESSING)
	checks.expect(counted >= base and counted < base + MANY,
			"the nodes taken out before they were visited are not counted (%d, from %d)" % [counted, base])
	removed.free()
	probes.release_census()

	# Two nodes of a subtree the walk is in, one visited and one still queued, moved under a parent still to visit.
	var later := Node.new()
	tree.root.add_child(later)
	var ticking := _ticking_subtree(MANY)
	tree.root.add_child(ticking)
	census = probes.acquire_census()
	walks = census.get_walks()
	await tree.process_frame
	checks.expect_eq(census.get_walks(), walks, "a walk of the moving subtree is under way after one frame")
	for moved: Node in [ticking.get_child(ticking.get_child_count() - 1), ticking.get_child(0)]:
		ticking.remove_child(moved)
		later.add_child(moved)
	checks.expect(await _walked(tree, census, 1, WALK_SECONDS), "the walk over the moved nodes ends")
	checks.expect_eq(census.get_count(GubbinsCensus.COUNT_PROCESSING), base + MANY,
			"a node moved under a parent still to visit is counted once")
	probes.release_census()
	later.free()
	ticking.free()


func _check_board_holds(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var pins := GubbinsPins.new()
	pins.ids = PackedStringArray(["nodes_processing"])
	var overlay := GubbinsOverlay.new()
	overlay.pins = pins
	overlay.probes = probes
	overlay.visible = false
	tree.root.add_child(overlay)
	await Checks.frames(tree, 2)
	checks.expect(not probes.is_census_on(), "a hidden board that shows a count holds no census")
	overlay.visible = true
	await Checks.frames(tree, 2)
	checks.expect(probes.is_census_on(), "a shown board that shows a count holds the census")
	overlay.visible = false
	await Checks.frames(tree, 2)
	checks.expect(not probes.is_any_on(), "a board hidden again lets the census go")
	overlay.free()


func _check_through_diagnosis(checks: Checks, tree: SceneTree) -> void:
	var made: Array = _counted_subtree()
	var subtree: Node = made[0]
	tree.root.add_child(subtree)
	var diagnosis := Proofs.evidence_diagnosis("nodes_processing >= 0", PackedStringArray(COUNTED.keys()))
	var probes := diagnosis.probes
	var reference := GubbinsProbes.new().acquire_census()
	var raised: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	checks.expect(not probes.is_census_on(), "an unheld diagnosis that reads a count holds no census")
	diagnosis.acquire()
	checks.expect(probes.is_census_on(), "a held diagnosis that reads a count holds the census")
	var started := Time.get_ticks_usec()
	while raised.is_empty() and Time.get_ticks_usec() - started < WALK_SECONDS * SECOND:
		await tree.process_frame
	reference.walk_now()
	var evidence: Dictionary = raised[0].get_evidence() if not raised.is_empty() else {}
	for id: String in COUNTED:
		checks.expect_eq(evidence.get(id, NAN), float(reference.get_count(COUNTED[id])),
				"the figure %s is the census's count" % id)
	diagnosis.release()
	checks.expect(not probes.is_any_on(), "a released diagnosis lets the census go")
	subtree.free()


func _check_view_figures(checks: Checks, tree: SceneTree) -> void:
	var world_environment := Environment.new()
	world_environment.sdfgi_enabled = true
	world_environment.ssil_enabled = true
	var world := WorldEnvironment.new()
	world.environment = world_environment
	var scene := Node3D.new()
	scene.add_child(world)
	tree.root.add_child(scene)
	var ids := PackedStringArray(["sdfgi", "volumetric_fog", "ssil", "gpu_integrated", "render_pixels"])
	ids.append_array(PackedStringArray(Proofs.RENDER_PASSES.keys()))
	var scale_before := tree.root.scaling_3d_scale
	tree.root.scaling_3d_scale = SCALE_3D
	var evidence := Proofs.figures_now(ids)
	checks.expect(evidence.get("sdfgi") == 1.0 and evidence.get("volumetric_fog") == 0.0 and
			evidence.get("ssil") == 1.0, "the environment figures read the world's environment (%s)" % evidence)

	var camera_environment := Environment.new()
	camera_environment.volumetric_fog_enabled = true
	var camera := Camera3D.new()
	camera.environment = camera_environment
	scene.add_child(camera)
	camera.current = true
	evidence = Proofs.figures_now(ids)
	checks.expect(evidence.get("sdfgi") == 0.0 and evidence.get("volumetric_fog") == 1.0 and
			evidence.get("ssil") == 0.0, "a camera's own environment comes before the world's (%s)" % evidence)

	var kinds := {RenderingDevice.DEVICE_TYPE_INTEGRATED_GPU: 1.0, RenderingDevice.DEVICE_TYPE_DISCRETE_GPU: 0.0,
			RenderingDevice.DEVICE_TYPE_VIRTUAL_GPU: 0.0, RenderingDevice.DEVICE_TYPE_CPU: 0.0}
	var kind := RenderingServer.get_video_adapter_type()
	var integrated: float = evidence.get("gpu_integrated", -1.0)
	checks.expect(integrated == kinds[kind] if kinds.has(kind) else is_nan(integrated),
			"the GPU's kind maps to gpu_integrated (%s for kind %d)" % [integrated, kind])
	var size := tree.root.get_visible_rect().size
	var scaled := roundf(size.x * SCALE_3D) * roundf(size.y * SCALE_3D)
	checks.expect(scaled != size.x * size.y, "the view's size (%s) tells a scaled count from an unscaled one" % size)
	checks.expect_eq(evidence.get("render_pixels"), scaled, "render_pixels is the view's size by its 3D scale")
	tree.root.scaling_3d_scale = scale_before
	var viewport := tree.root.get_viewport_rid()
	# Headless every pass reads 0, so this proves the path (the main view, read as a number), not the pass.
	for id: String in Proofs.RENDER_PASSES:
		var pass_of: Array = Proofs.RENDER_PASSES[id]
		checks.expect_eq(evidence.get(id), float(RenderingServer.viewport_get_render_info(viewport, pass_of[0],
				pass_of[1])), "the figure %s reads the main view as the engine does" % id)
	scene.free()
