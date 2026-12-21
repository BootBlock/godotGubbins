## Work for each pixel, done on the CPU (GPU, fragment): a picture whose every pixel is read, tinted by a moving ripple
## and written back in a loop on every frame, then sent to its texture.
extends Node2D

const WIDTH := 160
const HEIGHT := 90
const RIPPLE := 0.15
const RIPPLE_SPEED := 3.0
const SCALE := 4.0

var _time := 0.0
var _picture: Image
var _texture: ImageTexture
var _sprite: Sprite2D


func _ready() -> void:
	_picture = Image.create(WIDTH, HEIGHT, false, Image.FORMAT_RGBA8)
	_picture.fill(Color(0.2, 0.4, 0.6))
	_texture = ImageTexture.create_from_image(_picture)
	_sprite = Sprite2D.new()
	_sprite.texture = _texture
	_sprite.centered = false
	_sprite.scale = Vector2.ONE * SCALE
	add_child(_sprite)


func _process(delta: float) -> void:
	GubbinsScope.begin_for(&"picture.ripple", _sprite)
	GubbinsScope.elements(WIDTH * HEIGHT)
	_time += delta
	for y in HEIGHT:
		for x in WIDTH:
			var colour := _picture.get_pixel(x, y)
			colour.r = 0.5 + sin(x * RIPPLE + _time * RIPPLE_SPEED) * 0.25
			colour.g = 0.5 + cos(y * RIPPLE - _time * RIPPLE_SPEED) * 0.25
			_picture.set_pixel(x, y, colour)
	_texture.update(_picture)
	GubbinsScope.end()
