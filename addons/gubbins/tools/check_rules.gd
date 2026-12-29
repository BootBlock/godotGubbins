## Prints the ids of all rules that Diagnose judges the project by, and what is wrong with a rule that it left out.
##
## godot --headless --path <project> --script res://addons/gubbins/tools/check_rules.gd [-- <folder of rules>]
##
## It reads the folders of the Project Setting gubbins/rules/packs, or the folder that you give. It ends with 1 where a rule, a pack or an override has a fault.
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var folders := OS.get_cmdline_user_args()
	if not folders.is_empty():
		ProjectSettings.set_setting("gubbins/rules/packs", folders)
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.acquire()
	var problems := diagnosis.get_problems()
	print("rules: ", diagnosis.get_rule_ids())
	print("problems: ", problems)
	diagnosis.release()
	quit(0 if problems.is_empty() else 1)
