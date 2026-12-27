## Every script of the addon and of the sample project loads. The regression it catches: a script that no other check
## runs, such as a measurement or the windowed proofs, that still calls a function the library no longer has.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const ROOTS: PackedStringArray = ["res://addons/gubbins", "res://advisor", "res://bench", "res://benchmarks",
		"res://broken", "res://calibration", "res://demo", "res://diagnose"]


func run(checks: Checks, _tree: SceneTree) -> void:
	var found := 0
	for root in ROOTS:
		found += _check_folder(checks, root)
	checks.expect(found > 0, "there are scripts to load")


## Loads each script in `folder` and in the folders in it, and answers how many there are.
func _check_folder(checks: Checks, folder: String) -> int:
	var found := 0
	for file in DirAccess.get_files_at(folder):
		if file.get_extension() == "gd":
			var path := folder.path_join(file)
			var script := load(path) as GDScript
			checks.expect(script != null and script.can_instantiate(), "%s loads" % path)
			found += 1
	for inner in DirAccess.get_directories_at(folder):
		found += _check_folder(checks, folder.path_join(inner))
	return found
