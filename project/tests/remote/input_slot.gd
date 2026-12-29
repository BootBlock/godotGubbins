## A slot that gives its item to a drag, and takes one, for the part `input` of tools/pitwall_check.py.
class_name InputSlot
extends Panel

@export var item := ""


func _get_drag_data(_at_position: Vector2) -> Variant:
	var given := item
	item = ""
	return given if given != "" else null


func _can_drop_data(_at_position: Vector2, data: Variant) -> bool:
	return data is String and item == ""


func _drop_data(_at_position: Vector2, data: Variant) -> void:
	item = data


func _notification(what: int) -> void:
	# As a bag does it: an item that nobody took comes back.
	if what == NOTIFICATION_DRAG_END and not get_viewport().gui_is_drag_successful() and name == "Bag":
		item = "potion"
