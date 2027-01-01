## A compositor effect whose whole work is to clear a texture of its own, many times, so that it costs the graphics card time.
extends CompositorEffect

const SIZE := 2048
const CLEARS := 100

var _texture := RID()


func _init() -> void:
	effect_callback_type = EFFECT_CALLBACK_TYPE_POST_TRANSPARENT


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _texture.is_valid():
		RenderingServer.get_rendering_device().free_rid(_texture)


func _render_callback(_type: int, _data: RenderData) -> void:
	var device := RenderingServer.get_rendering_device()
	if device == null:
		return
	if not _texture.is_valid():
		var format := RDTextureFormat.new()
		format.width = SIZE
		format.height = SIZE
		format.format = RenderingDevice.DATA_FORMAT_R32G32B32A32_SFLOAT
		format.usage_bits = RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
		_texture = device.texture_create(format, RDTextureView.new())
	for _clear: int in CLEARS:
		device.texture_clear(_texture, Color.BLACK, 0, 1, 0, 1)
