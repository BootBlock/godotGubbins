# Find a node and read its values

The logs say that `Pier/Lamp` is missing. Look at what is there:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> inspect {"view": "tree", "path": "Harbour"}
<record>
> inspect {"view": "node", "path": "Harbour"}
<record>
```

The node has another name. Now look for the boat that never arrives:

```console
> session {"action": "pause"}
<record>
> inspect {"view": "node", "path": "Boats/Ferry", "properties": ["position", "speed", "course"]}
<record>
> session {"action": "step", "frames": 60}
<record>
> inspect {"view": "node", "path": "Boats/Ferry", "properties": ["position"]}
<record>
> session {"action": "stop"}
<record>
```

The position stays the same for 60 physics frames, because the course is zero. The line "Placed in" names the scene file to
correct.

## Find a node

- `tree` lists nodes to a depth of 3. Give `path` to start lower, or `depth` for more.
- `find` looks at every depth: a name such as `Boat*`, a class with `class:Node2D`, or a group with `group:moored`.
- A path begins at `/root`, or at the current scene without the first slash.
- A wrong path is answered with the nearest node and its children.

## Read a node

- Without `properties`, you get the script's variables, and the properties that differ from the default of the class. What is
  not listed has its default value.
- With `properties`, you get only those. `position:x` gives one part of a value.
- A long value is cut after 400 characters, and its full length follows.

## See how a value changes

`pause` stops the game's time, `step` lets a number of physics frames pass, and `inspect` works in between. A node whose
process mode is "always" goes on in a pause, and `pause` names such nodes. Use `resume` when you are done.
