# Does the memory grow?

Play the scene for some minutes of the game's time. With `--fixed-fps 60` they pass as fast as the computer can run the frames:

```console
$ godot --headless --fixed-fps 60 --path . --script res://addons/gubbins/tools/watch_memory.gd -- res://tests/memory/leaks.tscn 120
res://tests/memory/leaks.tscn: 120 s of the game in 1 s
memory: 46.53 MiB, 46.86 MiB, 47.27 MiB, 47.66 MiB, 48.06 MiB, 48.44 MiB: GROWS, +1.17 MiB a minute
objects: 1635, 1715, 1798, 1869, 1965, 2017: GROWS, +219 a minute
resources: 4, 4, 4, 4, 4, 4: level
nodes: 3, 11, 3, 4, 11, 8: level
lost nodes: 8, 88, 169, 250, 330, 411: GROWS, +242 a minute
lost nodes of Node2D: 258, then 483
memory_game.gd._log: 1290, then 2419 (/root/Leaks._log)
memory_game.gd._lost: 258, then 483 (/root/Leaks._lost)
verdict: GROWS
This is what 120 s of the game showed. A cache that still fills looks like a leak until it is full. Watch longer to tell them apart.
```

Each figure has six values, from the start to the end. The verdict is over the second half, so a load or a cache that fills once is no
growth. The exit code is 0 for level, 1 for growth, 2 for not known and 3 when nothing could be measured.

- **lost nodes** are in no tree, and nobody freed them. Look in the named script for `remove_child` and for a node that `new` or
  `instantiate` made. Use `queue_free`.
- **A list with two counts** had more and more elements in the second half. The place in brackets says where it is. Decide what removes an element.
- **Only `memory` grows:** a text that gets longer can hold it, or a list of an engine class, of C# or of a plugin. Take parts out of the scene until it is level.
- **Growth can be right,** such as in a level that gets more enemies.

Nobody plays in this run, and it reads each variable of your scripts fifteen times, so your getters run. If the growth needs an action, let a script of the scene do that action again and again.

After the cure, run the same command again. The verdict must be `level`.
