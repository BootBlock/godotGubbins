# The advisor's scenes

Each folder holds one scene. Each scene shows one kind of hot path, written the way that needs one kind of advice. Its
hot path is in a `GubbinsScope`, so the figures `scope.<name>`, `scope.<name>.calls` and their like measure it. The
native tests read each script and check the marks that its advice needs (`tests/native/test_static_read.cpp`).

To open one, run `godot --path project res://advisor/<name>/<name>.tscn`.

| Scene | Scope | What it shows | The advice it is for |
|---|---|---|---|
| `do_less_work` | `props.turn` | 400 props, each a node. 40 are before the camera. 40 turn, and the rest are still. The script steps every prop on every frame. | Do less work: skip what is out of view or still, and work out the angle from the time. No port. |
| `script_fix` | `units.nearest` | 40 units look for their nearest neighbour. The code has no types, looks up two nodes by name for each pair, and compares every unit with every unit. | Fix the script: add types, keep the nodes, use a better search. |
| `gpu_compute` | `particles.step` | 65,536 particles, each stepped from its own last state. The result goes to a `MultiMesh` only. | A compute shader. |
| `gpu_vertex` | `grass.sway` | 10,000 blades of grass. Each blade's sway comes from its place and the time, and goes to a `MultiMesh`. | A vertex shader. |
| `gpu_fragment` | `picture.ripple` | A picture of 160 by 90 pixels. The script reads and writes every pixel on every frame. | A fragment shader. |
| `native_cpp` | `foragers.live` | 2,000 small objects, each with a state, many branches and a random number generator. The game reads their total on the same frame. | C++ in a GDExtension. The GPU does not fit, because the script needs the result at once. |
| `engine_bound` | `bodies.sync` | 256 bodies. The loop only calls the physics server and the rendering server. | Not worth a rewrite: the calls stay in any language. |

The advice in the table is for the Forward+ and Mobile renderers. The Compatibility renderer has no compute shaders, so
`gpu_compute` gets C++ there.

The scenes make no claim about time. No figure for the gain of any change is measured here.
