## A field of coins to collect, laid out in rows across the level's floor.
extends Node3D

const Coin := preload("res://broken/coin.tscn")
const ROWS := 30
const COLUMNS := 40
const SPACING := 1.2
const HEIGHT := 0.8


func _ready() -> void:
	var origin := Vector3(-(COLUMNS - 1) * SPACING * 0.5, HEIGHT, -(ROWS - 1) * SPACING * 0.5)
	for row in ROWS:
		for column in COLUMNS:
			var coin: Node3D = Coin.instantiate()
			coin.name = "Coin_%d_%d" % [row, column]
			coin.position = origin + Vector3(column * SPACING, 0.0, row * SPACING)
			%Coins.add_child(coin)
