## A game for the checks of Pitwall's tool `experiment`. At its end it prints the value of `speed` that a save would keep.
##
## --panel: shows Redline's panel.
## --ask-close: a second after `speed` changed, it gets the notice by which a person closes the window.
extends Node

## Lower than the view of a headless game, because a click outside the view is refused.
const PANEL_SIZE := Vector2(360.0, 640.0)
const OWN_SPEED := 5.0

var speed := OWN_SPEED
var place := Vector3(1.0, 2.0, 3.0)
var tint := Color.WHITE
## The game writes it in each frame, as weather does.
var fog := 0.0
## Its setter keeps it at 10 or less.
var most := 10:
	set(value):
		most = mini(value, 10)
## Cuts `health`.
var health_limit := 100:
	set(value):
		health_limit = value
		health = mini(health, value)
var health := 90:
	set(value):
		health = mini(value, health_limit)
## Its setter never lets it fall, so no undo can give the first value back.
var wear := 1.0:
	set(value):
		wear = maxf(value, wear)
## Its setter closes the game while an experiment still writes, as far as the nodes can tell.
var closes_by := 0:
	set(value):
		if value != 0 and closes_by == 0:
			closes_by = value
			_tell_close()
		closes_by = value
## No type, as a parameter of a shader that nobody has set.
var picture: Variant = null
var has_picture: bool:
	get:
		return picture is Texture2D
## The game puts another one in its place as soon as its height changes.
var shared := BoxMesh.new()
var first_height: float:
	get:
		return _first_shared.size.y
var api_key := "hunter2swordfish"
## What the game itself saw of `fog` as it was about to write it.
var fog_before := 0.0
## A point on the line of the panel that ends an experiment, or (-1, -1).
var end_line: Vector2:
	get:
		for y: int in int(PANEL_SIZE.y) if _panel != null else 0:
			var at := Vector2(20.0, PANEL_SIZE.y - y)
			if _panel.get_tooltip(at).contains("changed by an experiment"):
				return at
		return Vector2(-1.0, -1.0)

var _panel: GubbinsPanelView = null
var _asks_close := false
var _first_shared := shared


func _ready() -> void:
	for argument: String in OS.get_cmdline_user_args():
		if argument == "--panel":
			_panel = GubbinsPanelView.new()
			add_child(_panel)
			_panel.size = PANEL_SIZE
		elif argument == "--ask-close":
			_asks_close = true


func _process(_delta: float) -> void:
	if shared == _first_shared and shared.size != Vector3.ONE:
		shared = BoxMesh.new()
	fog_before = fog
	fog = 0.25
	if _asks_close and speed != OWN_SPEED:
		_asks_close = false
		await get_tree().create_timer(1.0).timeout
		# In the order in which a window tells its nodes that a person closes it.
		_tell_close()
		get_tree().quit()


func _tell_close() -> void:
	for child: Node in get_tree().root.get_children(true):
		child.propagate_notification(NOTIFICATION_WM_CLOSE_REQUEST)


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		print("closes with speed ", speed)
	elif what == NOTIFICATION_EXIT_TREE:
		print("leaves with speed ", speed)
