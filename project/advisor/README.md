# The advisor's scenes

Each folder holds one scene. Each scene shows one kind of hot path, written the way that needs one kind of advice. Its
hot path is in a `GubbinsScope`, so the figures `scope.<name>`, `scope.<name>.calls` and their like measure it. The
native tests read each script. For the first four scenes they check the marks that the advice needs
(`tests/native/test_static_read.cpp`), and for the last four, with their near copies, the proof
(`tests/native/test_kernel_check.cpp`).

To open one, run `godot --path project res://advisor/<name>/<name>.tscn`.

| Scene | Scope | What it shows | The advice it is for |
|---|---|---|---|
| `do_less_work` | `props.turn` | 400 props, each a node. 40 are before the camera. 40 turn, and the rest are still. The script steps every prop on every frame. | Do less work: skip what is out of view or still, and work out the angle from the time. No port. |
| `script_fix` | `units.nearest` | 40 units look for their nearest neighbour. The code has no types, looks up two nodes by name for each pair, and compares every unit with every unit. | Fix the script: add types, keep the nodes, use a better search. |
| `native_cpp` | `foragers.live` | 2,000 small objects, each with a state, many branches and a random number generator. The game reads their total on the same frame. | C++ in a GDExtension. |
| `engine_bound` | `bodies.sync` | 256 bodies. The loop only calls the physics server and the rendering server. | Not worth a rewrite: the calls stay in any language. |
| `worker_thread` | `balls.bounce` | Up to 6,000 balls that bounce, each by itself. The game reads a place on the same frame. | Worker threads. |
| `compute_shader` | `sparks.fly` | Up to 24,000 sparks. Each place needs data that the script keeps for that spark, and only the drawing gets it. | A compute shader. |
| `vertex_shader` | `reeds.sway` | Up to 4,000 reeds. Each place comes from the reed's number and the time. | A vertex shader. |
| `fragment_shader` | `sign.paint` | An image of up to 128 by 128 pixels. Each pixel comes from its place and the time. | A fragment shader. |

The last four folders also hold a near copy, `<name>_near`. It looks almost the same, but one line makes that advice
wrong: a ball that follows the one before it, places that the script keeps, a lean that is stepped on each frame, and a
pixel that reads its neighbour. The advisor must not give the advice for it. To prove these scenes, turn on
`gubbins/advisor/read_types`.

The scenes make no claim about time. No figure for the gain of any change is measured here.
