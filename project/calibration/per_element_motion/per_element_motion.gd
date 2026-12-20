## The per-element motion, in GDScript: `steps` fixed steps of many independent particles (accelerate, damp, move,
## bounce off the floor at y = 0), returning the positions after the last step. Data-parallel work over many elements,
## the shape a compute or a vertex shader can take. The native version is CalibrationPerElementMotion.
extends RefCounted


func run(positions: PackedVector3Array, velocities: PackedVector3Array, acceleration: Vector3, damping: float,
		steps: int, delta: float) -> PackedVector3Array:
	# Copies, so the caller's arrays keep their values.
	var moved := positions.duplicate()
	var speeds := velocities.duplicate()
	for _step in steps:
		for index in moved.size():
			var velocity := speeds[index]
			velocity += acceleration * delta
			velocity *= damping
			var position := moved[index] + velocity * delta
			if position.y < 0.0:
				position.y = -position.y
				velocity.y = -velocity.y
			moved[index] = position
			speeds[index] = velocity
	return moved
