## The fixed inputs of the calibration pairs: one size constant and one builder a shape, each builder returning the
## arguments of the shape's `run` method in order. The parity check and a later timing harness build their inputs here,
## so both feed every version the same data. A builder takes its size, so a harness can scale a shape; the constants are
## the sizes the parity check runs.
extends RefCounted

## The first state of every sequence, so each run builds the same inputs.
const SEED := 20_261_220

const ARITHMETIC_COUNT := 100_000
## The polynomial the arithmetic loop evaluates (Horner's rule), highest power first.
const ARITHMETIC_COEFFICIENTS: Array[float] = [0.25, -1.5, 0.75, 2.0, -0.5, 1.25, 0.125]

const ENGINE_CALL_COUNT := 2_000
const ENGINE_CALL_SPACING := Vector3(0.5, 0.25, -0.75)
## The turn about the vertical axis a node index, in radians.
const ENGINE_CALL_TURN := 0.01

const CONTAINER_COUNT := 50_000
const CONTAINER_BUCKETS := 251

const STRING_COUNT := 4_000
const STRING_NAMES: Array[String] = ["speed", "health", "ammo", "score", "level", "angle", "range", "charge"]

const MOTION_COUNT := 4_096
const MOTION_STEPS := 60
const MOTION_DELTA := 1.0 / 60.0
const MOTION_ACCELERATION := Vector3(0.0, -9.81, 0.0)
const MOTION_DAMPING := 0.995


## A fixed sequence of whole numbers from 0 to 2^31 - 1 (a linear congruential generator), so the inputs are the same on
## every run and every platform.
class Sequence extends RefCounted:
	const MODULUS := 2_147_483_648
	## The middle of the range, which a builder subtracts for negative numbers.
	const MIDDLE := 1_073_741_824

	var _state: int


	func _init(first: int) -> void:
		_state = first % MODULUS


	func next_int() -> int:
		_state = (_state * 1_103_515_245 + 12_345) % MODULUS
		return _state


	## The next number scaled to the range from `low` (inclusive) to `high` (exclusive).
	func next_between(low: float, high: float) -> float:
		return low + (high - low) * float(next_int()) / float(MODULUS)


## The arguments of the arithmetic loop: the values and the polynomial's coefficients.
static func arithmetic_loop(count: int = ARITHMETIC_COUNT) -> Array:
	var sequence := Sequence.new(SEED)
	var values := PackedFloat64Array()
	values.resize(count)
	for index in count:
		values[index] = sequence.next_between(-1.0, 1.0)
	return [values, PackedFloat64Array(ARITHMETIC_COEFFICIENTS)]


## The arguments of the engine call loop: `count` nodes, the spacing and the turn. The nodes are outside the tree and
## belong to the caller, which frees them with `release`.
static func engine_call_loop(count: int = ENGINE_CALL_COUNT) -> Array:
	var nodes: Array[Node3D] = []
	nodes.resize(count)
	for index in count:
		nodes[index] = Node3D.new()
	return [nodes, ENGINE_CALL_SPACING, ENGINE_CALL_TURN]


## The arguments of the container churn: `count` keys and the bucket count.
static func container_churn(count: int = CONTAINER_COUNT) -> Array:
	var sequence := Sequence.new(SEED)
	var keys := PackedInt64Array()
	keys.resize(count)
	for index in count:
		keys[index] = sequence.next_int()
	return [keys, CONTAINER_BUCKETS]


## The arguments of the string building: `count` names and `count` values, some of them negative.
static func string_building(count: int = STRING_COUNT) -> Array:
	var sequence := Sequence.new(SEED)
	var names := PackedStringArray()
	var values := PackedInt64Array()
	names.resize(count)
	values.resize(count)
	for index in count:
		names[index] = STRING_NAMES[sequence.next_int() % STRING_NAMES.size()]
		values[index] = sequence.next_int() - Sequence.MIDDLE
	return [names, values]


## The arguments of the per-element motion: `count` positions above the floor, as many velocities, the acceleration,
## the damping, the step count and the step's length in seconds.
static func per_element_motion(count: int = MOTION_COUNT) -> Array:
	var sequence := Sequence.new(SEED)
	var positions := PackedVector3Array()
	var velocities := PackedVector3Array()
	positions.resize(count)
	velocities.resize(count)
	for index in count:
		positions[index] = Vector3(sequence.next_between(-50.0, 50.0), sequence.next_between(0.0, 20.0),
				sequence.next_between(-50.0, 50.0))
		velocities[index] = Vector3(sequence.next_between(-5.0, 5.0), sequence.next_between(-5.0, 5.0),
				sequence.next_between(-5.0, 5.0))
	return [positions, velocities, MOTION_ACCELERATION, MOTION_DAMPING, MOTION_STEPS, MOTION_DELTA]


## Frees every node among `arguments` (an engine call loop's nodes), which are outside the tree.
static func release(arguments: Array) -> void:
	for argument: Variant in arguments:
		if argument is Array:
			for item: Variant in argument:
				if item is Node:
					(item as Node).free()
