## A game world for the part `input-world` of tools/pitwall_check.py: bodies that stand free, behind each other, under a control,
## in a canvas layer and in a SubViewport. It tells which of them the engine picked for the last press.
class_name InputWorld
extends Node

const PICTURE := Vector2(60, 60)

var presses := 0
var knocks := 0
var picked := ""
## Where the left button went up last: the body or the area there.
var dropped := ""
var is_anything_down := false
var is_touch_only := "--no-mouse" in OS.get_cmdline_user_args()
## With --no-mouse after --, a finger is no mouse, and the world gets the touch itself. With --turn after --, it turns for as long as the left button is down.
var camera := Camera3D.new()


func _ready() -> void:
	Input.emulate_mouse_from_touch = not is_touch_only
	camera.position.z = 10
	camera.far = 100
	add_child(camera)
	var door := Node3D.new()
	door.name = "Door"
	add_child(door)
	var body := _body(door, "Body", Vector3(-9, 5, 0), BoxShape3D.new(), "Door")
	var mesh := MeshInstance3D.new()
	mesh.name = "Mesh"
	mesh.mesh = BoxMesh.new()
	body.add_child(mesh)

	var torus := TorusMesh.new()
	_body(self, "Ring", Vector3(-6, 5, 0), torus.create_trimesh_shape(), "Ring").rotation.x = PI / 2
	_body(self, "Wall", Vector3(0, 5, 0), _box(3), "Wall")
	_body(self, "Hid", Vector3(0, 5, -3), _box(1), "Hid")
	_body(self, "Half", Vector3(-1.4, 5, -3), _box(3), "Half")
	_body(self, "Shop", Vector3(4, 5, -3), _box(2), "Shop")
	_body(self, "Glass", Vector3(3.5, 4.2, 0), _box(3), "Glass").input_ray_pickable = false
	_body(self, "Chest", Vector3(9, 5, -3), _box(2), "Chest")
	var zone := Area3D.new()
	zone.name = "Zone"
	zone.position = Vector3(7.8, 4.2, 0)
	_add_shape(zone, _box(3))
	add_child(zone)
	zone.input_event.connect(func(_camera: Node, event: InputEvent, _at: Vector3, _normal: Vector3, _shape: int) -> void: _pick(event, "Zone"))
	_body(self, "Lost", Vector3(-9, 0, 0), _box(1), "Lost").collision_layer = 0
	_body(self, "Back", Vector3(0, 0, 20), _box(1), "Back")
	_body(self, "Far", Vector3(0, 0, -500), _box(1), "Far")
	_body(self, "Side", Vector3(500, 0, 0), _box(1), "Side")
	_body(self, "Gone", Vector3(-9, 2, 0), _box(1), "Gone").visible = false
	var bare := mesh.duplicate() as MeshInstance3D
	bare.name = "Bare"
	bare.position = Vector3(-6, 0, 0)
	add_child(bare)
	var mark := Marker3D.new()
	mark.name = "Mark"
	mark.position = Vector3(-9, 5, 0)
	add_child(mark)
	var mark_2d := Marker2D.new()
	mark_2d.name = "Mark2"
	mark_2d.position = Vector2(1100, 600)
	add_child(mark_2d)
	var timer := Timer.new()
	timer.name = "Timer"
	add_child(timer)

	_area(self, "Coin", Vector2(900, 500))
	var crate := StaticBody2D.new()
	crate.name = "Crate"
	crate.position = Vector2(910, 510)
	_add_shape_2d(crate)
	add_child(crate)
	var layer := CanvasLayer.new()
	layer.name = "Layer"
	layer.offset = Vector2(200, 0)
	add_child(layer)
	_area(layer, "Gem", Vector2(800, 400))
	var flat := Polygon2D.new()
	flat.name = "Flat"
	flat.position = Vector2(900, 300)
	flat.polygon = PackedVector2Array([Vector2.ZERO, Vector2(PICTURE.x, 0), PICTURE, Vector2(0, PICTURE.y)])
	add_child(flat)
	var picture := Sprite2D.new()
	picture.name = "Picture"
	picture.centered = false
	picture.position = Vector2(1000, 300)
	var texture := PlaceholderTexture2D.new()
	texture.size = Vector2(80, 80)
	picture.texture = texture
	add_child(picture)

	_area(self, "Under", Vector2(700, 560))
	_cover("Cover", Rect2(660, 520, 80, 80))
	_area(self, "Edge", Vector2(560, 560))
	_cover("Half cover", Rect2(520, 520, 60, 80))
	_area(self, "Seen", Vector2(420, 560))
	_cover("Film", Rect2(380, 520, 80, 80)).mouse_filter = Control.MOUSE_FILTER_PASS
	_add_screen("Screen", Vector2(20, 420), "Inside")
	_add_screen("Deaf", Vector2(20, 280), "Unheard").mouse_filter = Control.MOUSE_FILTER_IGNORE
	(_add_screen("Shut", Vector2(240, 280), "Unseen").get_node("View") as SubViewport).gui_disable_input = true
	var long := BoxShape3D.new()
	long.size = Vector3(16, 1, 1)
	_body(self, "Long", Vector3(20, -5, 0), long, "Long")
	_cover("Blind", Rect2(1040, 490, 112, 90))
	var knob := Button.new()
	knob.name = "Knob"
	knob.position = Vector2(480, 380)
	knob.size = Vector2(80, 40)
	knob.pressed.connect(func() -> void: knocks += 1)
	add_child(knob)
	for index: int in 5:
		_area(self, "Pile%d" % index, Vector2(700, 380))


func _process(_delta: float) -> void:
	is_anything_down = Input.is_anything_pressed()


func _physics_process(_delta: float) -> void:
	if "--turn" in OS.get_cmdline_user_args() and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
		camera.rotate_y(0.02)


func _input(event: InputEvent) -> void:
	if _is_button(event) and not event.is_pressed():
		dropped = ""
	if _is_press(event):
		presses += 1
		picked = ""


func _is_button(event: InputEvent) -> bool:
	return event is InputEventScreenTouch if is_touch_only else event is InputEventMouseButton


func _is_press(event: InputEvent) -> bool:
	return _is_button(event) and event.is_pressed()


func _pick(event: InputEvent, what: String) -> void:
	if _is_press(event):
		picked += what
	elif _is_button(event):
		dropped += what


## A view with a world of its own, and a body in it.
func _add_screen(title: String, at: Vector2, tells: String) -> SubViewportContainer:
	var screen := SubViewportContainer.new()
	screen.name = title
	screen.position = at
	screen.size = Vector2(200, 130)
	screen.stretch = true
	add_child(screen)
	var view := SubViewport.new()
	view.name = "View"
	view.own_world_3d = true
	view.physics_object_picking = true
	screen.add_child(view)
	var inner := Camera3D.new()
	inner.position.z = 5
	view.add_child(inner)
	_body(view, tells, Vector3(1, 1, 0), _box(1), tells)
	return screen


func _cover(title: String, where: Rect2) -> Panel:
	var panel := Panel.new()
	panel.name = title
	panel.position = where.position
	panel.size = where.size
	add_child(panel)
	return panel


static func _box(size: float) -> BoxShape3D:
	var box := BoxShape3D.new()
	box.size = Vector3(size, size, 1)
	return box


static func _add_shape(to: CollisionObject3D, shape: Shape3D) -> void:
	var node := CollisionShape3D.new()
	node.shape = shape
	to.add_child(node)


static func _add_shape_2d(to: CollisionObject2D) -> void:
	var node := CollisionShape2D.new()
	node.shape = CircleShape2D.new()
	(node.shape as CircleShape2D).radius = 30
	to.add_child(node)


func _body(to: Node, title: String, at: Vector3, shape: Shape3D, tells: String) -> StaticBody3D:
	var body := StaticBody3D.new()
	body.name = title
	body.position = at
	_add_shape(body, shape)
	to.add_child(body)
	body.input_event.connect(func(_camera: Node, event: InputEvent, _at: Vector3, _normal: Vector3, _shape: int) -> void: _pick(event, tells))
	return body


func _area(to: Node, title: String, at: Vector2) -> void:
	var area := Area2D.new()
	area.name = title
	area.position = at
	_add_shape_2d(area)
	to.add_child(area)
	area.input_event.connect(func(_view: Node, event: InputEvent, _shape: int) -> void: _pick(event, title))
