extends "res://tests/remote/reload/boat.gd"

var crew := 3
var heard := ""
var mast := Mast.new()


func hear() -> void:
	heard = "heard old"


func name_now() -> String:
	return "ferry old"
