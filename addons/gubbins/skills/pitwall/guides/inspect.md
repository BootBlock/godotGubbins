# Find a node and read its values

The harbour's log says that the node `Pier/Lamp` is missing. Look at what is there instead:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 6. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> inspect {"view": "tree", "path": "Pier"}
harbour-4f2a: running, process frame 22. 2 nodes, to depth 3.
Pier (Node2D), 1 child
  Lantern (Polygon2D) res://samples/harbour/lantern.gd
```

The node has another name. "Placed in" in the next answer names the scene file to correct. Now look for the boat that never
arrives:

```console
> session {"action": "pause"}
harbour-4f2a: paused by an agent, process frame 39.
> inspect {"view": "node", "path": "Boats/Ferry"}
harbour-4f2a: paused by an agent, process frame 57.
/root/Harbour/Boats/Ferry (Polygon2D)
Script: res://samples/harbour/boat.gd
Placed in: res://samples/harbour/harbour.tscn
Variables of the script:
  speed = 60.0
  course = (0.0, 0.0)
Properties that differ from the default of the class:
  position = (100.0, 300.0)
  color = (0.9, 0.9, 0.85, 1.0)
  polygon = [(-30.0, -10.0), (30.0, -10.0), (20.0, 10.0), (-20.0, 10.0)]
> session {"action": "step", "frames": 60}
harbour-4f2a: paused by an agent, process frame 225. 60 physics frames ran.
> inspect {"view": "node", "path": "Boats/Ferry", "properties": ["position", "speed", "course"]}
harbour-4f2a: paused by an agent, process frame 239.
/root/Harbour/Boats/Ferry (Polygon2D)
Script: res://samples/harbour/boat.gd
Placed in: res://samples/harbour/harbour.tscn
Properties:
  position = (100.0, 300.0)
  speed = 60.0
  course = (0.0, 0.0)
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

The position is the same after 60 physics frames, because the course is zero.

## Find a node

- `tree` lists nodes to a depth of 3. Pass `path` to start lower, or `depth` for more levels.
- `find` searches every depth. `*lamp*` finds part of a name, in capitals or not. `class:Light2D` finds a class and those that
  extend it, also a script's `class_name`. `group:moored` finds a group.
- A path starts at `/root`. Without the leading slash, it starts at the current scene: `Boats/Ferry` is a child of a child of
  the scene's root.
- If the path is wrong, the error names the nearest node and its children.

## Read a node

- Without `properties`, you get the script's variables, and the stored properties that differ from the default of the class. You
  also get the node's groups, and what each of its signals calls.
- With `properties`, you get only those. `position:x` gives one part of a value.
- To find out why something cannot be seen, read its parents too. A hidden parent hides a node whose own `visible` is true.
- A text is cut after 400 characters.

## See how a value changes

Pause the game, let a number of physics frames pass with `step`, and use `inspect` in between. `step` needs a paused game. Nodes
whose process mode is "always" keep running, and the answer to `pause` names the first ten. Use `resume` when you are done.
To see every step, or a value that is wrong only for a moment, use [`watch`](watch.md).
