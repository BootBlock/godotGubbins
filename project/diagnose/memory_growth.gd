## A list that only grows (MEM-GROWTH-001): the history of a game that keeps each entry and never removes one. No object, no
## resource and no node comes with it, so only the bytes show it.
extends "res://diagnose/proof_scene.gd"

## Sized from the rule's threshold, `slope(static_memory, 30s) > 20480`: three times as much, in small entries as a history
## has.
const PER_SECOND := 60.0
const ENTRY_BYTES := 1024

var _history: Array[PackedByteArray] = []


func _ready() -> void:
	cause_each(PER_SECOND, remember)


func remember() -> void:
	var entry := PackedByteArray()
	entry.resize(ENTRY_BYTES)
	_history.append(entry)
