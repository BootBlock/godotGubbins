# The figures that a rule can read

A trigger or a cost of [a rule](diagnose.md#a-rule) names figures. This page has each name. A Redline layout and a benchmark take
the same names. `GubbinsFigures.get_ids()` lists them in a running game, and `GubbinsFigures.describe(id)` explains one.

| Question | Section |
|---|---|
| Which figures are there? | [The figures](#the-figures) |
| How are nodes, lights and VoxelGI counted? | [The census of the tree](#the-census-of-the-tree) |
| Which messages count? | [Log messages](#log-messages) |
| Which functions count as idle? | [Idle log functions](#idle-log-functions) |
| Where do SDFGI, fog, SSIL and the pixels come from? | [The main view's settings](#the-main-views-settings) |

## The figures

A metric id is any figure id of the figure catalogue that is one number (`GubbinsFigures.get_ids()`
lists them; the panel and the rules read the one catalogue). A heading, a graph, a table and the
text `bound_by` are not metrics. Write an id in quotes where it has a character other than letters,
digits, `_`, `.` and `/`: `'gpu_renderer_pass.Render Shadows.p95' > 3`. Single and double quotes do
the same. An id that has one of them goes in the other. The `evidence` list takes ids without
quotes.

| Family | Ids | Read as |
|---|---|---|
| Parts of the frame | `frame`, `work`, `physics`, `process`, `draw` with `.mean` or `.last` | The mean over the diagnose window of every frame timed in it, never one frame's. |
| Their statistics | the same parts with `.worst`, `.p50`, `.p95`, `.p99`, `.low_1`, `.low_01` | Over the last 1,200 frames, at the window's end. |
| Frame rate | `fps` | From the window's mean frame. |
| Render times | `gpu`, `render_cpu` | The main view's measured times, sampled four times a second and meaned over the window (unmeasured until the view's measurement has a reading: the engine reads 0 before, as it does headless, and it measures none while the window is minimised). |
| Engine counters | `draw_calls`, `primitives`, `objects_drawn`, `objects`, `resources`, `nodes`, `orphan_nodes`, `static_memory`, `video_memory`, `texture_memory`, `buffer_memory`, `streaming_texture_memory`, `physics_3d_active`, `physics_3d_pairs`, `physics_3d_islands`, `physics_2d_active`, `physics_2d_pairs`, `physics_2d_islands`, `navigation_maps`, `navigation_agents`, `navigation_polygons`, `audio_latency` | At the window's end. |
| Pipeline compilations | `compiles_canvas`, `compiles_mesh`, `compiles_surface`, `compiles_draw`, `compiles_specialisation` | Counts since the game started, at the window's end (`slope` gives a rate). |
| Machine memory | `machine_physical_free` of `machine_physical`, `machine_commit_free` of `machine_commit_limit` | In bytes, read once a second on a worker thread ([counters.md](counters.md#the-machines-memory)). |
| Counters, while it runs | `counter.process_cpu`, `counter.machine_cpu`, `counter.process_private`, `counter.process_resident`, `counter.gpu_load`, `counter.gpu_load_others`, `counter.video_memory_used`, `counter.video_memory_budget`, `counter.video_memory_total` | Read once a second on a worker thread while a rule holds one; unknown where the platform gives none ([counters.md](counters.md)). |
| GPU passes, while it runs | `gpu_pass.<path>` and `gpu_renderer_pass.<path>`, with `.median`, `.p95`, `.p99`, `.worst` or `.share` | The GPU time of a pass over the last 1,200 frames; unknown where the pass did not run or the renderer has no rendering device ([gpu_passes.md](gpu_passes.md)). |
| Engine settings | `physics_interpolation` (1 or 0), `physics_ticks`, `physics_step` (ms), `max_physics_steps`, `max_fps`, `vsync` (1 or 0), `frame_cap` (ms) | At the window's end. |
| The census of the tree | `nodes_processing`, `nodes_physics_processing`, `shadow_lights`, `voxel_gi` | The counts of the last whole walk of the tree (below); unmeasured until the first walk ends. |
| Render passes | `visible_draw_calls`, `visible_primitives`, `shadow_draw_calls`, `shadow_primitives` | The main view's last frame, by pass (`RenderingServer.viewport_get_render_info`), at the window's end. |
| The main view's settings | `sdfgi`, `volumetric_fog`, `ssil` (1 or 0), `render_pixels`, `gpu_integrated` (1 or 0) | At the window's end (below). |
| "Bound by" | `bound_by.<cause>`: `none`, `capped`, `gpu`, `memory`, `video_memory`, `physics`, `process`, `draw`, `waiting`, `host` | 1 while the last verdict is that cause, else 0; unmeasured before the first verdict. Diagnose's own family (above). |
| Cost scopes | `scope.<name>`, and with `.own`, `.calls`, `.active`, `.worst`, `.unseen`, `.unchanged`, `.elements` or `.scaling` | The scope's time a frame in milliseconds, every thread together; its own time on the main thread; its calls a frame; its mean time in the frames that ran it; its longest time in one frame; and what its notes say of those calls: over the last 1,200 frames recorded (`.scaling`: over its last 1,200 calls that gave their elements), at the window's end. Reading one holds the scopes' recording; unmeasured before a frame is recorded. Capture's family ([capture.md](scopes.md#its-figures)). |
| Hitches | `hitches` | The hitches the hitch recorder recorded in the last 60 seconds, at the window's end; unmeasured while no Redline panel or overlay holds the recorder (reading it holds nothing). Capture's family. |
| Log messages | `log.per_frame`, `log.per_second` | The messages that the game printed in the last whole second, at the window's end; unmeasured before the first (below). Diagnose's own family. |
| Idle log functions | `log.idle_hooks` | The `_process` and `_physics_process` functions that only print and that run while their switch is off, counted for each node, from the last whole walk of the tree (below). Unmeasured until the first walk ends. Diagnose's own family. |
| A headset, while its module runs | `xr.wait`, `xr.render_submit`, `xr.period`, `xr.refresh`, `xr.interval`, `xr.lead`, `xr.late_frames`, `xr.late_refreshes`, `xr.should_render` | At the window's end ([xr.md](xr.md)). |
| Budgets | `budget.<figure>`, such as `budget.frame_ms`, `budget.gpu_ms`, `budget.draw_calls` | The host's budget at the tier in force (read again when the host changes), written as the figure it budgets is (`budget.draw_calls` as a count, 2,000). |
| Your sources | `<source key>/<row>` | A millisecond row is sampled at its rate and meaned over the window; any other row is its last value. |
| Your custom monitors | the monitor's name, such as `game/enemies` | `Performance.get_custom_monitor` at the window's end (a time monitor in milliseconds). |

## The census of the tree

No engine monitor counts the nodes that process, so a census walks the
whole tree, every node with its internal children, once every two seconds (the walk rate, 0.5 Hz),
only while a diagnosis or a board that reads one of its counts holds it (`GubbinsProbes`
`acquire_census`); unheld it does no work at all. Its cost is a walk: a few engine calls a node, so
linear in the nodes in the tree. A walk visits at most 512 nodes a frame, so a large tree spreads it
over frames and no frame pays the whole walk, and its counts are published when it ends. A node
added, removed or moved during a walk may be counted or missed by that walk, never twice: the walk
keeps the ids it has visited (in a set it reuses, so it allocates only when the tree outgrows every
walk before), and passes over a node taken out of the tree with its subtree. It counts:

- `nodes_processing`: the nodes whose process or physics process is on and that can process now
  (not disabled, not paused); `nodes_physics_processing`, those whose physics process is on.
- `shadow_lights`: the `Light3D` nodes visible in the tree with their shadow on, of any kind.
- `voxel_gi`: the `VoxelGI` volumes visible in the tree.

`GubbinsCensus.walk_now()` takes a whole walk at once, for a tool or a check.

## Log messages

While a rule or a board reads `log.per_frame` or `log.per_second`, Diagnose hears each message
that the engine prints, on the thread that prints it, and counts it. Errors, warnings and the output
of `printerr` do not count: a game must report those. For a sample of the messages, about four in a
tenth of a second at 30 messages in that time, it also reads which script line printed them. A
finding that rests on these figures names up to eight of those lines, each with its share of the
messages of the last 10 to 20 seconds (`GubbinsFinding.get_places()`). The share is an estimate.
Diagnose adds its logger to the engine when the first reader holds a log figure. The logger then
stays until the game ends, because the engine cannot safely remove one while another thread prints.
With no reader, a message costs one call and one check. It does not see files that a script writes
itself (`FileAccess`), nor a timer or a thread that exists only for a diagnostic.

## Idle log functions

A check such as `if trace:` in `_process` stops the output, but the engine
still calls the function on each node. `log.idle_hooks` counts those calls. While a rule or a board
reads it, Diagnose walks the tree once every five seconds. A walk visits at most 512 nodes a frame.
Diagnose looks only at the nodes that process, and only at GDScript. It reads the source of each of
their scripts once, and again only when the source changes. In a frame that reads a script, each 64
characters of the source count as one node. To compare a source with the one read before, 1,024
characters count as one. One long script is still read whole in one frame.

A function counts only where its source proves that it does nothing now:

- It has one check, `if trace:` around the calls that print, or `if not trace: return` before them.
- Everything else in it is `print`, `print_rich`, `print_verbose` or another function that prints.
  `push_error`, `push_warning` and `printerr` are not diagnostics.
- The switch is a variable of the same script, with no `set` and no `get`, so reading it runs no code.
- The switch now has the value with which the function prints nothing.

All other functions are left out, also one that asks an autoload or a constant for its switch. The
figure is thus a lowest count. A finding that rests on it names up to eight functions, each with its
script line, its switch and its number of nodes. Where no script has its source, as in an exported
game, the figure is unmeasured.

## The main view's settings

`sdfgi`, `volumetric_fog` and `ssil` read the environment the main
view draws with: its current camera's own environment, else its world's, else the world's fallback;
a view with none (a 2D game) reads 0. `render_pixels` is the main view's size scaled by its 3D
resolution scale, in each direction. `gpu_integrated` is 1 where the graphics adapter says it is
integrated, 0 where it is discrete, virtual or the processor, and unmeasured where it says neither
(as headless). The engine gives no reading of the video memory's size; Counters'
`counter.video_memory_total` gives the adapter's, where the platform does, to tell a small card from
a large one.
