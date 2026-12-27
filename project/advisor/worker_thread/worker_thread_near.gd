## The near copy of `worker_thread.gd`: each ball follows the one before it, which has already moved. So the turns must
## run one after the other.
extends "res://diagnose/proof_scene.gd"

const SIZES: Array[int] = [1500, 3000, 6000]
const FLOOR := 0.0

var _points := PackedVector3Array()
var _speeds := PackedVector3Array()
var _turn := 0
## The highest ball: the game's own logic, from this frame's places.
var highest := 0.0


func _ready() -> void:
	add_camera(Vector3(0, 3, 6), Vector3.ZERO)
	for index in SIZES[-1]:
		_points.append(Vector3(index % 40, index % 9, index % 13))
		_speeds.append(Vector3(0.1, index % 3, 0.2))


func _process(delta: float) -> void:
	_turn = (_turn + 1) % SIZES.size()
	_bounce(SIZES[_turn], delta)
	highest = _points[0].y


func _bounce(count: int, delta: float) -> void:
	GubbinsScope.begin(&"balls.bounce")
	GubbinsScope.elements(count)
	for i in count:
		var point := _points[i]
		var velocity := _speeds[i]
		velocity.y -= 9.8 * delta
		point += velocity * delta
		if i > 0:
			point.x = _points[i - 1].x + 0.1
		if point.y < FLOOR:
			point.y = FLOOR
			velocity.y = absf(velocity.y) * 0.9
		_points[i] = point
		_speeds[i] = velocity
	GubbinsScope.end()
