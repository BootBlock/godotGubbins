## The parity check of the calibration pairs: runs each GDScript version and its native version on the same fixed inputs
## (calibration_inputs.gd) and checks that the results are equal, whole numbers and text exactly and floats within
## MAX_ULP. It measures no time.
## Run, after `project/calibration/native` is built and the project is imported:
##     godot --headless --path project --script res://calibration/run_parity.gd
## Exit code 0 when every check passes, 1 otherwise.
extends SceneTree

const Checks := preload("res://tests/checks.gd")
const BrokenChecks := preload("res://tests/broken_checks.gd")
const Inputs := preload("res://calibration/calibration_inputs.gd")

const EXTENSION_PATH := "res://calibration/native/calibration.gdextension"
## The shapes, each a folder that holds its versions, named as the folder is.
const SHAPES: Array[String] = [
	"arithmetic_loop",
	"engine_call_loop",
	"container_churn",
	"string_building",
]

## How far apart two floats may be: in steps from one float to the next.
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
	var broken := BrokenChecks.new()
	OS.add_logger(broken)
	_check_native_versions()
	OS.remove_logger(broken)
	for fault in broken.take():
		_checks.fail(fault)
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
		var source := load(_path_of(shape)) as GDScript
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
			var apart := _ulp_between(native, scripted)
			_checks.expect(apart <= MAX_ULP, "%s: %s and %s are %d steps apart" % [shape, native, scripted, apart])
		_:
			_checks.fail("%s: no comparison for a %s" % [shape, type_string(typeof(scripted))])


## How many 64-bit floats lie from `first` to `second`. Two finite floats of one sign are as far apart as their bits,
## read as whole numbers.
func _ulp_between(first: float, second: float) -> int:
	if first == second:
		return 0
	if not is_finite(first) or not is_finite(second) or (first < 0.0) != (second < 0.0):
		return FAR_APART
	_bytes.encode_double(0, first)
	_bytes.encode_double(8, second)
	return absi(_bytes.decode_s64(0) - _bytes.decode_s64(8))


func _path_of(shape: String) -> String:
	return "res://calibration/%s/%s.gd" % [shape, shape]
