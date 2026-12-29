## A slot that gives its item to a drag, and takes one, for the part `input` of tools/pitwall_check.py.
class_name InputSlot
extends Panel

## The last one that was asked to take an item: the mouse is over it with one.
static var asked := ""

@export var item := ""

var drops := 0
var _given := ""


func _get_drag_data(_at_position: Vector2) -> Variant:
	if item == "":
		return null
	asked = ""
	_given = item
	item = ""
	# It is under the mouse all the way, and nothing may take it for the slot there.
	var picture := TextureRect.new()
	var texture := PlaceholderTexture2D.new()
	texture.size = Vector2(20, 20)
	picture.texture = texture
	picture.position = Vector2(-10, -10)
	var preview := Control.new()
	preview.add_child(picture)
	set_drag_preview(preview)
	return _given


func _can_drop_data(_at_position: Vector2, data: Variant) -> bool:
	asked = name
	return data is String and item == ""


func _drop_data(_at_position: Vector2, data: Variant) -> void:
	item = data
	drops += 1


func _notification(what: int) -> void:
	# As a bag does it: an item that nobody took comes back.
	if what == NOTIFICATION_DRAG_END:
		if not get_viewport().gui_is_drag_successful() and _given != "":
			item = _given
		_given = ""
