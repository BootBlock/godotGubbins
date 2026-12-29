# Warn when code takes too long, and change the limits

## Let the running game warn you

1. Put a [cost scope](record.md) around the code. Here it is `enemies.think`.
2. Write a rule, a text resource, in a folder of its own:

   ```ini res://my_rules/enemies.tres
   [gd_resource type="GubbinsRule" format=3]

   [resource]
   id = "GAME-ENEMIES-001"
   title = &"The enemies take too long to think"
   area = &"cpu"
   trigger = "scope.enemies.think.active > 2ms for 3s"
   cost = "max(0, scope.enemies.think.active - 2)"
   evidence = PackedStringArray("scope.enemies.think.active", "scope.enemies.think.worst", "scope.enemies.think.calls")
   ```

3. Check it. A rule with a fault is left out, and `problems` says why:

   ```console
   $ godot --headless --path . --script res://addons/gubbins/tools/check_rules.gd -- res://my_rules
   rules: ["CPU-SCRIPT-001", "CPU-NODES-001", "GPU-COMPILE-001", "CPU-DRAWCALLS-001", "GPU-SHADOW-001", "GPU-FILL-001", "GPU-GI-001", "PHYS-JITTER-001", "PHYS-COST-001", "MEM-LEAK-001", "CPU-LOG-001", "CPU-LOG-002", "GAME-ENEMIES-001"]
   problems: []
   ```

4. Name the folder in `project.godot`, and add the autoload that warns:

   ```ini
   [autoload]

   Warn="*res://addons/gubbins/tools/warn.gd"

   [gubbins]

   rules/packs=PackedStringArray("res://my_rules")
   ```

   The warning is in the output, with the evidence. It comes once, and again after the problem went away and came back. A release build
   does not warn.
5. Show that it works: lower the limit until it warns, and then set it back. Or add work to the scope.

### Which figure?

Each is over the last 1,200 frames, which is 20 s at 60 frames a second:

| Figure | Use it for |
|---|---|
| `scope.enemies.think.active` | The usual time in the frames that run the code. Correct for `_physics_process` too, which does not run in each frame |
| `scope.enemies.think.worst` | The longest frame, so that one slow frame warns: `scope.enemies.think.worst > 2ms`. Another program on the computer can cause one too |
| `scope.enemies.think` | The mean over all frames, also those that did not run it. A rare or physics scope reads low |

A trigger compares figures with `<`, `<=`, `>`, `>=`, `==` and `!=`, joins them with `and`, `or` and `not`, and may end with the time
that it must hold. See [the trigger language](https://github.com/BootBlock/godotGubbins/blob/main/docs/diagnose.md#the-trigger-language) and
[the figures](https://github.com/BootBlock/godotGubbins/blob/main/docs/metrics.md#the-figures).

To make a build fail instead, use a [benchmark](prove.md) with a limit.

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
