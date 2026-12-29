# Change the limits, or write a rule

## The game has another target

The shipped budgets are for 60 frames a second on a desktop. For another target, copy `addons/gubbins/budgets/default.tres`, change
the numbers, and give the file to the host when the game starts:

```gdscript
GubbinsHost.get_installed().budgets = load("res://my_budgets.tres")
```

Never raise a budget to make a finding go away. Ask the user what the game must reach.

## Switch a rule off

The user may not want a rule, for example because the game has its own answer to it. The Project Setting `gubbins/rules/overrides`
takes `off`, `on`, `info`, `warning` or `critical` for each rule:

```ini
[gubbins]

rules/overrides={
"GPU-GI-001": "off"
}
```

## Write a rule

A rule is a text resource. Put it in a folder of its own, and list the folder in the Project Setting `gubbins/rules/packs`:

```ini res://my_rules/enemies.tres
[gd_resource type="GubbinsRule" format=3]

[resource]
id = "GAME-ENEMIES-001"
title = &"The enemies take too long to think"
area = &"cpu"
trigger = "scope.enemies.think > 2ms for 3s"
cost = "max(0, scope.enemies.think - 2)"
evidence = PackedStringArray("scope.enemies.think", "scope.enemies.think.calls")
```

This script tells you whether the rules are correct. A rule with a fault is left out:

```gdscript res://check_rules.gd
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	ProjectSettings.set_setting("gubbins/rules/packs", PackedStringArray(["res://my_rules"]))
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.acquire()
	print("rules: ", diagnosis.get_rule_ids())
	print("problems: ", diagnosis.get_problems())
	diagnosis.release()
	quit()
```

```console
$ godot --headless --path . --script res://check_rules.gd
rules: ["CPU-SCRIPT-001", "CPU-NODES-001", "GPU-COMPILE-001", "CPU-DRAWCALLS-001", "GPU-SHADOW-001", "GPU-FILL-001", "GPU-GI-001", "PHYS-JITTER-001", "PHYS-COST-001", "MEM-LEAK-001", "CPU-LOG-001", "CPU-LOG-002", "GAME-ENEMIES-001"]
problems: []
```

A trigger compares figures with `<`, `<=`, `>`, `>=`, `==` and `!=`, joins them with `and`, `or` and `not`, and ends with the time that it must
hold. The functions and figures that it can read are in
[the trigger language](https://github.com/BootBlock/godotGubbins/blob/main/docs/diagnose.md#the-trigger-language).
