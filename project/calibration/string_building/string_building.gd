## The string building, in GDScript: one "name=value;" entry a pair, appended to one String. Text built a call, the
## shape that allocates on every append. The native version is CalibrationStringBuilding.
extends RefCounted


func run(names: PackedStringArray, values: PackedInt64Array) -> String:
	var text := ""
	for index in names.size():
		text += names[index] + "=" + str(values[index]) + ";"
	return text
