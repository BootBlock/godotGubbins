## The near copy of `fragment_shader.gd`: each pixel reads the one to its left, which this frame has already set. So the
## pixels must be set one after the other.
extends "res://diagnose/proof_scene.gd"

const SIZES: Array[int] = [64, 96, 128]

var _texture: ImageTexture
var _textures: Array[ImageTexture] = []
var _turn := 0


func _ready() -> void:
	add_camera(Vector3(0, 0, 3), Vector3.ZERO)
	for size in SIZES:
		_textures.append(ImageTexture.create_from_image(Image.create(size, size, false, Image.FORMAT_RGBA8)))
	_texture = _textures[0]
	var board := Sprite3D.new()
	board.texture = _texture
	add_child(board)


func _process(_delta: float) -> void:
	_turn = (_turn + 1) % SIZES.size()
	_paint(_textures[_turn], SIZES[_turn])


func _paint(texture: ImageTexture, size: int) -> void:
	GubbinsScope.begin(&"sign.paint")
	GubbinsScope.elements(size * size)
	var time := Time.get_ticks_msec() * 0.001
	var image := Image.create(size, size, false, Image.FORMAT_RGBA8)
	for y in size:
		for x in size:
			var left := image.get_pixel(maxi(x - 1, 0), y)
			image.set_pixel(x, y, Color(left.r * 0.9 + 0.1 * sin(time), y * 0.01, 0.2))
	texture.update(image)
	GubbinsScope.end()
