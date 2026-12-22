## The engine call loop, in GDScript: three engine calls a node (place it, turn it, read its transform back) and the
## sum of what it reads. The time is mostly inside the engine, so a port gains little: the shape that teaches the
## advisor "not worth it". Every call sets the same state, so a run gives the same result whatever ran before. The native
## version is CalibrationEngineCallLoop.
extends RefCounted


func run(nodes: Array[Node3D], spacing: Vector3, turn: float) -> float:
	var total := 0.0
	for index in nodes.size():
		var node := nodes[index]
		node.position = spacing * float(index)
		node.rotation = Vector3(0.0, turn * float(index), 0.0)
		var transform := node.transform
		total += transform.origin.x + transform.basis.x.z
	return total
