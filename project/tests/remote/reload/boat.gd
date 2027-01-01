extends RefCounted

static var loads := 0

var load_kg := 1


class Mast:
	var height := 2

	func sink() -> float:
		return height * 1.0


func say() -> String:
	return "boat old " + name_now()


func name_now() -> String:
	return "unnamed"
