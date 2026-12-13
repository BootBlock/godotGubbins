## Headless checks of the staged addon. Exit code 0 when every check passes, 1 otherwise.
## Run: godot --headless --path project --script res://tests/run_tests.gd [-- --expect-stale]
## With --expect-stale, the library must report itself stale (CI runs it after corrupting the
## recorded hashes, to prove the check can fail).
extends SceneTree

const EXTENSION_PATH := "res://addons/gubbins/gubbins.gdextension"

var _failures: PackedStringArray = []


func _initialize() -> void:
	_check_extension_loaded()
	_check_version_matches_repository()
	_check_library_status()
	for failure in _failures:
		printerr("FAIL: ", failure)
	print("%d check(s) failed." % _failures.size() if not _failures.is_empty() else "All checks passed.")
	quit(1 if not _failures.is_empty() else 0)


func _check_extension_loaded() -> void:
	if not GDExtensionManager.is_extension_loaded(EXTENSION_PATH):
		_failures.append("%s is not loaded" % EXTENSION_PATH)
	if not ClassDB.class_exists(&"GubbinsInfo"):
		_failures.append("GubbinsInfo is not registered")


func _check_version_matches_repository() -> void:
	if not ClassDB.class_exists(&"GubbinsInfo"):
		return
	var version_path := ProjectSettings.globalize_path("res://").path_join("../VERSION").simplify_path()
	var expected := FileAccess.get_file_as_string(version_path).strip_edges()
	if expected.is_empty():
		_failures.append("the repository's VERSION file could not be read")
		return
	var reported: String = ClassDB.class_call_static(&"GubbinsInfo", &"get_version")
	if reported != expected:
		_failures.append("GubbinsInfo.get_version() is '%s', VERSION is '%s'" % [reported, expected])


func _check_library_status() -> void:
	if not ClassDB.class_exists(&"GubbinsInfo"):
		return
	var expect_stale := OS.get_cmdline_user_args().has("--expect-stale")
	var expected: int = ClassDB.class_get_integer_constant(
			&"GubbinsInfo", &"LIBRARY_STALE" if expect_stale else &"LIBRARY_CURRENT")
	var reported: int = ClassDB.class_call_static(&"GubbinsInfo", &"get_library_status")
	if reported != expected:
		_failures.append("GubbinsInfo.get_library_status() is %d, expected %d (%s)" % [
				reported, expected, "stale" if expect_stale else "current"])
