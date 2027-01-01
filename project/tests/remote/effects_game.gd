## A game for the checks of `experiment` with the action `effects`: it has every effect that the tool can switch, all on.
##
## --writes-glow: switches its glow on again in each frame, as a game does that fades it.
## --fsr2: its upscaler is FSR 2, which mixes frames in place of TAA.
## --above-full-size: its 3D picture is larger than the window, for which the engine has no upscaler and keeps TAA.
## --scatters-by=<grid, solid or shader>: only the cells of a grid map, a solid made from a mesh, or a shader that includes
##   another file scatter light below their surface.
## --settle: for each effect alone, switches it off and on many times, and prints the time of the graphics card in each
##   frame after a switch. Then it quits.
## --leaves-out: for each effect that is a node, prints whether the picture without its layers is the one without the
##   node, and how far both are from the picture with it. Then it quits.
extends Node3D

const EffectsWork := preload("res://tests/remote/effects_work.gd")
const VIEW := Vector2i(1920, 1080)
## The effects that are nodes, which the tool leaves out by their layers.
const NODES: Array[StringName] = [&"voxel_gi", &"decals", &"reflection_probes", &"particles"]
const SCATTERING := &"subsurface_scattering"
const SCATTERS_BY := "--scatters-by="
## So many of each, because one alone costs a fast graphics card less than its time differs from frame to frame.
const LAMPS := 6
const DECALS_A_SIDE := 5
const PROBES := 6
const SWITCHES := 12
const FRAMES := 100
## Until the pipelines of an effect are compiled, and all that it builds up is there.
const WARM_FRAMES := 240
const PICTURE_FRAMES := 60

## Whether every effect has the value that it began with.
var is_own: bool:
	get:
		return changed.is_empty()
var changed: PackedStringArray:
	get:
		var names := PackedStringArray()
		for id: StringName in _places:
			for place: Place in _places[id]:
				if place.owner.get(place.property) != place.on:
					names.append("%s:%s" % [id, place.property])
		return names

var _places: Dictionary[StringName, Array] = {}
var _environment := Environment.new()


## One value that turns an effect off.
class Place:
	var owner: Object
	var property: StringName
	var on: Variant
	var off: Variant

	func _init(of: Object, called: StringName, without: Variant) -> void:
		owner = of
		property = called
		off = without
		on = of.get(called)


func _ready() -> void:
	_build_scene()
	_build_view()
	_build_nodes()
	var arguments := OS.get_cmdline_user_args()
	set_process(arguments.has("--writes-glow"))
	if is_processing():
		# A measurement pauses the game, and this one writes its glow even then.
		process_mode = Node.PROCESS_MODE_ALWAYS
	if arguments.has("--above-full-size"):
		get_window().scaling_3d_scale = 1.5
	if arguments.has("--fsr2"):
		get_window().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
	if arguments.has("--settle") or arguments.has("--leaves-out"):
		DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
		get_window().size = VIEW
		print("card: ", RenderingServer.get_video_adapter_name())
		if arguments.has("--settle"):
			await _print_settling()
		else:
			await _print_left_out()
		get_tree().quit()


func _process(_delta: float) -> void:
	_environment.glow_enabled = true


func _add(id: StringName, of: Object, property: StringName, off: Variant) -> void:
	_places.get_or_add(id, []).append(Place.new(of, property, off))


func _material(colour: Color, metallic := 0.0) -> StandardMaterial3D:
	var material := StandardMaterial3D.new()
	material.albedo_color = colour
	material.metallic = metallic
	material.roughness = 0.1 if metallic > 0.0 else 0.8
	return material


func _solid(mesh: PrimitiveMesh, at: Vector3, material: Material) -> void:
	var solid := MeshInstance3D.new()
	solid.mesh = mesh
	solid.mesh.surface_set_material(0, material)
	solid.position = at
	solid.gi_mode = GeometryInstance3D.GI_MODE_STATIC
	add_child(solid)


func _build_scene() -> void:
	var floor_mesh := PlaneMesh.new()
	floor_mesh.size = Vector2(20.0, 20.0)
	_solid(floor_mesh, Vector3.ZERO, _material(Color(0.6, 0.6, 0.6)))
	_solid(SphereMesh.new(), Vector3(-1.5, 0.5, 0.0), _material(Color.WHITE, 1.0))
	var glowing := _material(Color.ORANGE)
	glowing.emission_enabled = true
	glowing.emission = Color.ORANGE
	glowing.emission_energy_multiplier = 4.0
	_solid(BoxMesh.new(), Vector3(0.0, 0.5, -1.5), glowing)
	var skin := _material(Color(0.9, 0.6, 0.5))
	skin.subsurf_scatter_enabled = true
	skin.subsurf_scatter_strength = 1.0
	_build_skin(skin)


func _build_skin(skin: StandardMaterial3D) -> void:
	var by := ""
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with(SCATTERS_BY):
			by = argument.trim_prefix(SCATTERS_BY)
	var place := Vector3(1.5, 0.5, 0.0)
	var ball := SphereMesh.new()
	match by:
		"grid":
			ball.material = skin
			var cells := GridMap.new()
			cells.mesh_library = MeshLibrary.new()
			cells.mesh_library.create_item(0)
			cells.mesh_library.set_item_mesh(0, ball)
			cells.set_cell_item(Vector3i.ZERO, 0)
			cells.position = place
			add_child(cells)
		"solid":
			ball.material = skin
			var solid := CSGMesh3D.new()
			solid.mesh = ball
			solid.position = place
			add_child(solid)
		"shader":
			var own := ShaderMaterial.new()
			own.shader = load("res://tests/remote/effects_skin.gdshader")
			_solid(ball, place, own)
		_:
			_solid(ball, place, skin)


func _build_view() -> void:
	_environment.background_mode = Environment.BG_COLOR
	_environment.background_color = Color(0.3, 0.4, 0.6)
	for effect: StringName in [&"ssao", &"ssil", &"ssr", &"sdfgi", &"glow", &"fog", &"volumetric_fog"]:
		_environment.set("%s_enabled" % effect, true)
		_add(effect, _environment, "%s_enabled" % effect, false)
	var compositor := Compositor.new()
	compositor.compositor_effects = [EffectsWork.new()]
	_add(&"compositor", compositor.compositor_effects[0], &"enabled", false)
	var world := WorldEnvironment.new()
	world.environment = _environment
	world.compositor = compositor
	add_child(world)

	var attributes := CameraAttributesPractical.new()
	attributes.dof_blur_far_enabled = true
	attributes.dof_blur_far_distance = 4.0
	attributes.dof_blur_near_enabled = true
	_add(&"depth_of_field", attributes, &"dof_blur_far_enabled", false)
	_add(&"depth_of_field", attributes, &"dof_blur_near_enabled", false)
	var camera := Camera3D.new()
	camera.name = "Camera3D"
	camera.attributes = attributes
	camera.position = Vector3(0.0, 2.0, 5.0)
	camera.rotation_degrees.x = -15.0
	add_child(camera)

	var window := get_window()
	window.msaa_3d = Viewport.MSAA_4X
	window.use_taa = true
	window.screen_space_aa = Viewport.SCREEN_SPACE_AA_SMAA
	window.scaling_3d_scale = 0.5
	_add(&"msaa", window, &"msaa_3d", Viewport.MSAA_DISABLED)
	_add(&"taa", window, &"use_taa", false)
	_add(&"screen_aa", window, &"screen_space_aa", Viewport.SCREEN_SPACE_AA_DISABLED)
	_add(&"upscaling", window, &"scaling_3d_scale", 1.0)


func _build_nodes() -> void:
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50.0, 30.0, 0.0)
	_lamp(&"sun_shadows", sun)
	for index: int in LAMPS:
		var lamp := OmniLight3D.new()
		lamp.position = Vector3(index - 0.5 * (LAMPS - 1), 2.5, 1.0)
		lamp.light_energy = 1.0 / LAMPS
		_lamp(&"lamp_shadows", lamp)

	var picture := _checks()
	for index: int in DECALS_A_SIDE * DECALS_A_SIDE:
		var decal := Decal.new()
		decal.texture_albedo = picture
		decal.position = Vector3(index % DECALS_A_SIDE - 2.0, 0.0, floorf(float(index) / DECALS_A_SIDE) - 1.0)
		_leave_out(&"decals", decal)
	for index: int in PROBES:
		var probe := ReflectionProbe.new()
		probe.size = Vector3(12.0, 6.0, 12.0)
		probe.position = Vector3(index - 0.5 * (PROBES - 1), 1.5, 0.0)
		_leave_out(&"reflection_probes", probe)

	var sparks := GPUParticles3D.new()
	sparks.amount = 4000
	sparks.process_material = ParticleProcessMaterial.new()
	(sparks.process_material as ParticleProcessMaterial).initial_velocity_max = 2.0
	sparks.draw_pass_1 = QuadMesh.new()
	sparks.position = Vector3(-3.0, 3.0, -2.0)
	_leave_out(&"particles", sparks)
	var drops := CPUParticles3D.new()
	drops.amount = 200
	drops.mesh = QuadMesh.new()
	drops.position = Vector3(3.0, 3.0, -2.0)
	_leave_out(&"particles", drops)

	# The last, because it is made from what the scene has by then.
	var light := VoxelGI.new()
	light.size = Vector3(12.0, 6.0, 12.0)
	light.position.y = 2.0
	light.subdiv = VoxelGI.SUBDIV_64
	_leave_out(&"voxel_gi", light)
	light.bake(self)


func _lamp(id: StringName, light: Light3D) -> void:
	light.shadow_enabled = true
	add_child(light)
	_add(id, light, &"shadow_enabled", false)


func _leave_out(id: StringName, node: VisualInstance3D) -> void:
	add_child(node)
	_add(id, node, &"layers", 0)


func _checks() -> ImageTexture:
	var image := Image.create_empty(64, 64, false, Image.FORMAT_RGBA8)
	image.fill(Color.RED)
	return ImageTexture.create_from_image(image)


func _switch(id: StringName, is_on: bool) -> void:
	if id == SCATTERING:
		RenderingServer.sub_surface_scattering_set_quality(
				RenderingServer.SUB_SURFACE_SCATTERING_QUALITY_MEDIUM if is_on else RenderingServer.SUB_SURFACE_SCATTERING_QUALITY_DISABLED)
		return
	for place: Place in _places[id]:
		place.owner.set(place.property, place.on if is_on else place.off)


func _all_off() -> void:
	for id: StringName in _places:
		_switch(id, false)
	_switch(SCATTERING, false)


func _frames(count: int) -> void:
	for _frame: int in count:
		await get_tree().process_frame


func _print_settling() -> void:
	_all_off()
	var view := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(view, true)
	var ids: Array[StringName] = _places.keys()
	ids.append(SCATTERING)
	for id: StringName in ids:
		await _print_settling_of(id, view)
	# The other kind of upscaler, which keeps something from frame to frame.
	get_window().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
	_add(&"upscaling", get_window(), &"scaling_3d_mode", Viewport.SCALING_3D_MODE_BILINEAR)
	await _print_settling_of(&"upscaling", view)


func _print_settling_of(id: StringName, view: RID) -> void:
	_switch(id, true)
	await _frames(WARM_FRAMES)
	var times: Array[Array] = [[], []]
	for turn: int in 2 * SWITCHES:
		_switch(id, turn % 2 == 1)
		var of_turn := PackedFloat64Array()
		for _frame: int in FRAMES:
			await get_tree().process_frame
			of_turn.append(snappedf(RenderingServer.viewport_get_measured_render_time_gpu(view), 0.0001))
		times[turn % 2].append(of_turn)
	_switch(id, false)
	print("settle: ", JSON.stringify({"id": id, "off": times[0], "on": times[1]}))


func _print_left_out() -> void:
	_all_off()
	for id: StringName in NODES:
		_switch(id, true)
		var with_it := await _picture()
		_switch(id, false)
		var without_layers := await _picture()
		_switch(id, true)
		for place: Place in _places[id]:
			(place.owner as Node3D).visible = false
		var hidden := await _picture()
		_switch(id, false)
		print("left out: ", JSON.stringify({"id": id, "from_hidden": _most_difference(without_layers, hidden), "from_shown": _most_difference(without_layers, with_it)}))


func _picture() -> Image:
	await _frames(PICTURE_FRAMES)
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


## The most that one colour of one pixel differs, of 255.
func _most_difference(one: Image, other: Image) -> int:
	var most := 0
	var first := one.get_data()
	var second := other.get_data()
	for index: int in first.size():
		most = maxi(most, absi(first[index] - second[index]))
	return most
