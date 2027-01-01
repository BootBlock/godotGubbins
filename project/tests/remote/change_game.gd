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


func _ready() -> void:
	for argument: String in OS.get_cmdline_user_args():
		if argument == "--panel":
			_panel = GubbinsPanelView.new()
			add_child(_panel)
			_panel.size = PANEL_SIZE
		elif argument == "--ask-close":
			_asks_close = true


func _process(_delta: float) -> void:
	fog_before = fog
	fog = 0.25
	if _asks_close and speed != OWN_SPEED:
		_asks_close = false
		await get_tree().create_timer(1.0).timeout
		# In the order in which a window tells its nodes that a person closes it.
		for child: Node in get_tree().root.get_children(true):
			child.propagate_notification(NOTIFICATION_WM_CLOSE_REQUEST)
		get_tree().quit()


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		print("closes with speed ", speed)
	elif what == NOTIFICATION_EXIT_TREE:
		print("leaves with speed ", speed)
