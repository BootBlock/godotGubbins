# Show the figures in the game

Add this to a scene that is always there, such as the first one or an autoload. The key F3 shows and hides it:

```gdscript res://performance_layer.gd
extends CanvasLayer

var _panel := GubbinsPanelView.new()
var _findings := GubbinsFindingsView.new()


func _ready() -> void:
	layer = 100
	visible = false
	_panel.size.x = 440
	_panel.set_anchors_and_offsets_preset(Control.PRESET_LEFT_WIDE, Control.PRESET_MODE_KEEP_WIDTH, 16)
	add_child(_panel)
	_findings.position = Vector2(472, 16)
	_findings.size = Vector2(440, 600)
	add_child(_findings)


func _unhandled_key_input(event: InputEvent) -> void:
	if event.is_pressed() and not event.is_echo() and (event as InputEventKey).keycode == KEY_F3:
		visible = not visible
```

To see that the layer loads and has rows, without a window on the screen:

```gdscript res://check_layer.gd
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var shown: CanvasLayer = load("res://performance_layer.gd").new()
	root.add_child(shown)
	shown.visible = true
	await create_timer(1.0).timeout
	for board in shown.find_children("*", "GubbinsPanelView", true, false):
		print("rows: ", board.get_row_count(), ", active: ", board.is_active())
	quit()
```

```console
$ godot --headless --path . --script res://check_layer.gd
rows: 12, active: true
```

The panel has the figures and graphs in tabs. The findings view lists the problems, what to do about each, and has **Copy prompt for an agent**.
Both do no work while they are hidden.
The arrow keys, Page Up, Page Down, Enter and Escape reach everything in the panel once it has the focus, which a click gives it.
If the game needs all keys, set `_panel.focus_mode = Control.FOCUS_NONE`.

- **Only a few figures:** add a `GubbinsOverlay` in place of the panel. It shows the pinned rows in a corner. A right-click on a row of
  the panel pins it.
- **Other rows:** give the panel a `GubbinsLayout`. `GubbinsFigures.get_ids()` lists every id, and `GubbinsFigures.describe(id)` explains
  one. A scope is `scope.<name>`.
- **Light or high contrast:** set `GubbinsHost.get_installed().colour_scheme` to `GubbinsHost.SCHEME_LIGHT` or
  `GubbinsHost.SCHEME_HIGH_CONTRAST`. The views have only their own theme, and no theme of the game reaches them.
- **Not in the released game:** leave the layer out of the exported scenes, or set `gubbins/modules/redline/enabled` and
  `gubbins/modules/guide/enabled` to `false`.
