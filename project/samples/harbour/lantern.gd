## The lantern on the pier. Its contact is loose: it goes nearly dark for a moment, too short to see in one look.
## The argument --repaired after -- mends the contact.
extends Polygon2D

const TICKS_A_TURN := 60
const TICKS_DARK := 3

var brightness := 1.0

var _ticks := 0
var _is_loose := true


func _ready() -> void:
	_is_loose = "--repaired" not in OS.get_cmdline_user_args()


func _physics_process(_delta: float) -> void:
	_ticks += 1
	brightness = 0.2 if _is_loose and _ticks % TICKS_A_TURN >= TICKS_A_TURN - TICKS_DARK else 1.0
	self_modulate = Color.WHITE * brightness
