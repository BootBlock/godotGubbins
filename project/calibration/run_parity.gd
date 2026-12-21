## The parity check of the calibration pairs: runs each GDScript version and its native version on the same fixed inputs
## (calibration_inputs.gd) and checks that the results are equal, whole numbers and text exactly and floats within
## MAX_ULP. The compute and vertex versions are checked for compiling only. It measures no time.
## Run, after `project/calibration/native` is built and the project is imported:
##     godot --headless --path project --script res://calibration/run_parity.gd
## Exit code 0 when every check passes, 1 otherwise. A run with no RenderingDevice (as headless) says so and leaves out
## the one check that needs it.
extends SceneTree

const Checks := preload("res://tests/checks.gd")
const Inputs := preload("res://calibration/calibration_inputs.gd")

const EXTENSION_PATH := "res://calibration/native/calibration.gdextension"
## The shapes, each a folder that holds its versions, named as the folder is.
const SHAPES: Array[String] = [
	"arithmetic_loop",
	"engine_call_loop",
	"container_churn",
	"string_building",
	"per_element_motion",
]
const COMPUTE_SHAPES: Array[String] = ["arithmetic_loop", "container_churn", "per_element_motion"]
## The shapes with a vertex version, and the uniforms a host sets on each.
const VERTEX_UNIFORMS: Dictionary[String, Array] = {
	"per_element_motion": ["acceleration", "damping_rate", "elapsed"],
}

## How far apart two floats may be: in steps from one float to the next of the same width.
const MAX_ULP := 4
## The distance of two floats that no count of steps describes: an unequal sign, an infinity or a NaN.
const FAR_APART := 9_223_372_036_854_775_807

var _checks := Checks.new()
## The bytes two floats are read through, kept for every comparison.
var _bytes := PackedByteArray()


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	_bytes.resize(16)
	_checks.group = "native"
	_check_native_versions()
	_checks.group = "compute"
	_check_compute_versions()
	_checks.group = "vertex"
	_check_vertex_versions()
	for failure in _checks.failures:
		printerr("FAIL: ", failure)
	print("%d check(s) failed." % _checks.failures.size() if not _checks.failures.is_empty() else
			"All %d checks passed." % _checks.passed)
	quit(1 if not _checks.failures.is_empty() else 0)


func _check_native_versions() -> void:
	var status := GDExtensionManager.load_extension(EXTENSION_PATH)
	if status != GDExtensionManager.LOAD_STATUS_OK and status != GDExtensionManager.LOAD_STATUS_ALREADY_LOADED:
		_checks.fail("%s did not load; build project/calibration/native first" % EXTENSION_PATH)
		return
	for shape in SHAPES:
		var source := load(_path_of(shape, "gd")) as GDScript
		var native_name := "Calibration" + shape.to_pascal_case()
		if source == null or not source.can_instantiate():
			_checks.fail("%s: the GDScript version did not load" % shape)
		elif not ClassDB.can_instantiate(native_name):
			_checks.fail("%s: the library has no class %s" % [shape, native_name])
		else:
			var scripted: RefCounted = source.new()
			var native: RefCounted = ClassDB.instantiate(native_name)
			_expect_equal(shape, _result_of(native, shape), _result_of(scripted, shape))


## The result of `version` on inputs of its own, so no version sees what another left behind.
func _result_of(version: RefCounted, shape: String) -> Variant:
	var inputs := Inputs.new()
	var arguments: Array = inputs.call(shape)
	var result: Variant = version.callv("run", arguments)
	Inputs.release(arguments)
	return result


func _expect_equal(shape: String, native: Variant, scripted: Variant) -> void:
	if typeof(native) != typeof(scripted):
		_checks.fail("%s: the native result is a %s and the GDScript result a %s" % [shape,
				type_string(typeof(native)), type_string(typeof(scripted))])
		return
	match typeof(scripted):
		TYPE_INT:
			_checks.expect_eq(native, scripted, shape)
		TYPE_STRING:
			# The texts are long, so a failure names the lengths and not the texts.
			var native_text: String = native
			var scripted_text: String = scripted
			_checks.expect(native_text == scripted_text, "%s: the texts differ (%d and %d characters)" % [shape,
					native_text.length(), scripted_text.length()])
		TYPE_FLOAT:
			var apart := _ulp_between(native, scripted, false)
			_checks.expect(apart <= MAX_ULP, "%s: %s and %s are %d steps apart" % [shape, native, scripted, apart])
		TYPE_PACKED_VECTOR3_ARRAY:
			_expect_equal_vectors(shape, native, scripted)
		_:
			_checks.fail("%s: no comparison for a %s" % [shape, type_string(typeof(scripted))])


func _expect_equal_vectors(shape: String, native: PackedVector3Array, scripted: PackedVector3Array) -> void:
	if native.size() != scripted.size():
		_checks.fail("%s: %d native and %d GDScript elements" % [shape, native.size(), scripted.size()])
		return
	var worst := 0
	var worst_index := 0
	for index in scripted.size():
		for axis in 3:
			var apart := _ulp_between(native[index][axis], scripted[index][axis], true)
			if apart > worst:
				worst = apart
				worst_index = index
	_checks.expect(worst <= MAX_ULP, "%s: the elements are up to %d steps apart (at %d)" % [shape, worst, worst_index])


## How many floats of one width lie from `first` to `second`: 32-bit ones (a vector's component) with `single`, else
## 64-bit ones. Two finite floats of one sign are as far apart as their bits, read as whole numbers.
func _ulp_between(first: float, second: float, single: bool) -> int:
	if first == second:
		return 0
	if not is_finite(first) or not is_finite(second) or (first < 0.0) != (second < 0.0):
		return FAR_APART
	if single:
		_bytes.encode_float(0, first)
		_bytes.encode_float(8, second)
		return absi(_bytes.decode_s32(0) - _bytes.decode_s32(8))
	_bytes.encode_double(0, first)
	_bytes.encode_double(8, second)
	return absi(_bytes.decode_s64(0) - _bytes.decode_s64(8))


## Checks each compute version's compiled code, which the import writes with no GPU, and makes its pipeline where there
## is a RenderingDevice.
func _check_compute_versions() -> void:
	var device := RenderingServer.create_local_rendering_device()
	if device == null:
		print("compute pipelines: skipped: no RenderingDevice")
	for shape in COMPUTE_SHAPES:
		var path := _path_of(shape, "glsl")
		var file: RDShaderFile = null
		if ResourceLoader.exists(path):
			file = load(path) as RDShaderFile
		if file == null:
			_checks.fail("%s did not load; import the project first" % path)
			continue
		if not file.get_base_error().is_empty():
			_checks.fail("%s: %s" % [path, file.get_base_error()])
			continue
		var spirv := file.get_spirv()
		var compile_error := spirv.get_stage_compile_error(RenderingDevice.SHADER_STAGE_COMPUTE)
		var compiled := compile_error.is_empty() \
				and not spirv.get_stage_bytecode(RenderingDevice.SHADER_STAGE_COMPUTE).is_empty()
		_checks.expect(compiled, "%s did not compile: %s" % [path, compile_error])
		if compiled and device != null:
			_checks.expect(_makes_pipeline(device, spirv, shape), "%s: the device made no pipeline of it" % path)
	if device != null:
		device.free()


func _makes_pipeline(device: RenderingDevice, spirv: RDShaderSPIRV, shape: String) -> bool:
	var shader := device.shader_create_from_spirv(spirv, shape)
	if not shader.is_valid():
		return false
	var pipeline := device.compute_pipeline_create(shader)
	var made := pipeline.is_valid()
	if made:
		device.free_rid(pipeline)
	device.free_rid(shader)
	return made


## Checks that each vertex version compiles: the renderer lists a shader's uniforms only after it has compiled it, and
## the headless renderer compiles it as well.
func _check_vertex_versions() -> void:
	for shape in VERTEX_UNIFORMS:
		var path := _path_of(shape, "gdshader")
		var shader := load(path) as Shader
		if shader == null:
			_checks.fail("%s did not load" % path)
			continue
		_checks.expect(shader.get_mode() == Shader.MODE_SPATIAL, "%s is not a spatial shader" % path)
		var listed: Array[String] = []
		for uniform: Dictionary in shader.get_shader_uniform_list():
			listed.append(uniform["name"])
		for expected: String in VERTEX_UNIFORMS[shape]:
			_checks.expect(listed.has(expected), "%s did not compile with the uniform %s (it lists %s)" % [path,
					expected, listed])


func _path_of(shape: String, extension: String) -> String:
	return "res://calibration/%s/%s.%s" % [shape, shape, extension]
