# The core rules: twelve common performance problems

These are the rules that ship with [Diagnose](diagnose.md), in `addons/gubbins/rules/core`. For what to do about a finding, read
[its guidance](guide.md#guidance).

## The rules

The shipped core pack, `addons/gubbins/rules/core/`, covers the twelve most common performance
problems. Each rule's time thresholds are the host's budgets (`budget.<figure>`, the shipped
`addons/gubbins/budgets/default.tres` aims at 60 frames a second), so a game that sets its own
budgets sets its own thresholds; a rule whose budget the host does not give stays quiet. Each
waits for its sustain window before it is raised, so a hitch never raises one: three windows,
two for `GPU-COMPILE-001`, five for `CPU-LOG-001`, six for `CPU-LOG-002` and twenty for the leak rule.

| Id | Fires when | Why that threshold | Cost |
|---|---|---|---|
| `CPU-SCRIPT-001` | `process.mean > budget.process_ms for 3s` | The process step (scripts and nodes) over its budget, 4 ms of a 16.7 ms frame by default, the share left once physics, the CPU's half of rendering and the GPU's wait are paid. | The excess over the budget. |
| `CPU-NODES-001` | `nodes_processing > budget.nodes_processing for 3s` | Each process call costs its dispatch however little it does; Godot's own advice is to turn processing off where it is not needed. The budget (1,000 nodes) is the suite's chosen default, not a figure from Godot's documentation. | A proxy, assumed and not measured: a microsecond a node past the budget (`* 0.001` ms), a guess at a call's dispatch that ranks the finding below a measured excess of a millisecond or more. The real cost a call is to be measured in the deferred measurement block. |
| `GPU-COMPILE-001` | `slope(compiles_draw, 1s) > 0 for 2s` | A pipeline compiled as a frame draws stalls that frame (the first sight of a material or a pass); since Godot 4.4 the ubershaders should leave none, so compiles in two windows in a row are a run of first-sight hitches. Forward+ and Mobile. | The worst frame's excess over the frame budget. |
| `CPU-DRAWCALLS-001` | `draw_calls > budget.draw_calls and draw.mean > budget.draw_ms and bound_by.gpu == 0 for 3s` | Many draw calls cost the CPU's half of rendering. The budget (2,000) is the suite's chosen default for a desktop at 60 frames a second, not a figure from Godot's documentation: a starting point a game replaces with its own. It fires only when the draw step is also over its time budget and the GPU is not what holds the frame, so the count alone never fires it. | The draw step's excess over its budget. |
| `GPU-SHADOW-001` | `gpu > budget.gpu_ms and shadow_primitives >= visible_primitives for 3s` | A shadowed omni light draws the scene up to six times and a directional light up to four; when the shadow passes draw at least as much as the camera sees, shadows are at least half of the geometry the GPU draws. | The GPU's excess over its budget, times the shadow passes' share of the primitives. |
| `GPU-FILL-001` | `gpu > budget.gpu_ms and primitives < budget.primitives / 4 and draw_calls < budget.draw_calls / 4` and no GI or volumetric effect on, `for 3s` | The GPU over its budget while the geometry is under a quarter of its budgets: the time goes on pixels, overdraw, transparency, costly shaders or the resolution. It is a proxy: the engine gives no per-pass GPU time, so it cannot tell overdraw from a costly shader or a high resolution, nor see a fill cost hidden under heavy geometry. | The GPU's excess over its budget. |
| `GPU-GI-001` | `gpu > budget.gpu_ms and (sdfgi == 1 or volumetric_fog == 1 or ssil == 1 or voxel_gi > 0) for 3s` | SDFGI, VoxelGI, SSIL and volumetric fog are Forward+'s costliest effects, which Godot's documentation advises against on low-end and integrated GPUs; weak hardware is hardware whose GPU misses its budget with them on. Forward+ only. | The GPU's excess over its budget. |
| `PHYS-JITTER-001` | `physics_interpolation == 0`, a body awake or a node physics processing, and the frame cap (`frame_cap`) more than 0.5 ms from the physics step's interval, `for 3s` | Without interpolation a body is drawn where the last physics step left it, so where the frame rate is not the physics rate (uncapped, a different cap or display rate) motion stutters; Godot's documentation recommends interpolation. It cannot see whether the bodies are on screen, nor a cap that is a whole multiple of the physics rate. | 0: it costs no frame time, so it ranks below every finding that does. |
| `PHYS-COST-001` | `physics.mean > budget.physics_ms for 3s` | The physics steps over their budget, 4 ms by default; past it, a slow step can make the next frame run more steps and fall further behind. | The excess over the budget. |
| `MEM-LEAK-001` | `slope(orphan_nodes, 5s) > 0.5 or slope(resources, 5s) > 0.5 or slope(objects, 5s) > 10 for 20s` | Godot's documentation names a rising orphan node count a leak. A rise each five seconds held for twenty: a load or a pool filled once is a step, which holds for at most five windows, and a spike for at most three, so neither fires it. It sees leaks of about one node or resource every two seconds or faster (ten objects a second); a slower leak is missed. Critical. | 0: it costs no frame time yet. |
| `CPU-LOG-001` | `log.per_second > 20 for 5s` | A message a frame at 30 frames a second, or a message a physics step at 30 steps a second, is 30 messages a second: the threshold is two thirds of that. Messages about events come at this rate only in bursts, and the five seconds leave those out. Errors and warnings do not count. | 0: the engine gives no time for a message, so it ranks below every finding with a measured cost. |
| `CPU-LOG-002` | `log.idle_hooks > 0 for 6s` | A function that only prints and whose switch is off does nothing, so one is one too many. The tree is walked every five seconds, so six windows need two walks that agree. It is a hint (`SEVERITY_INFO`), since a few such calls cost little. | The proxy of `CPU-NODES-001`, assumed and not measured: a microsecond a call. |

Each rule names the guidance that explains it (`guide.cpu.script`, `guide.cpu.nodes_processing`,
`guide.gpu.pipeline_compiles`, `guide.cpu.draw_calls`, `guide.gpu.shadows`, `guide.gpu.overdraw`,
`guide.gpu.global_illumination`, `guide.physics.jitter`, `guide.physics.cost`,
`guide.memory.leaks`, `guide.cpu.log`, `guide.cpu.idle_log`), shipped in Guide's core guidance pack ([guide.md](guide.md)).
