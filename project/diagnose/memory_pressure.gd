## A machine that is almost out of memory (MEM-PRESSURE-001). The memory of the machine is not filled, as every other
## program would suffer: the budget of what must be free is set above all that the machine has.
extends "res://diagnose/proof_scene.gd"

const FLOOR := &"machine_physical_free_bytes"

var _budgets_before: GubbinsBudget


func _enter_tree() -> void:
	var host := GubbinsHost.get_installed()
	_budgets_before = host.budgets
	var short: GubbinsBudget = _budgets_before.duplicate(true)
	var tiers := short.tiers.duplicate(true)
	tiers[&"default"][FLOOR] = 2.0 ** 50
	short.tiers = tiers
	host.budgets = short


func _exit_tree() -> void:
	GubbinsHost.get_installed().budgets = _budgets_before
