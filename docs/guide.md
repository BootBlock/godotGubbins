# Guide: guidance, verified fixes and prompts for an agent

Guide explains each finding Diagnose raises and helps you act on it. For each rule it gives
**guidance**: what the finding means, its likely causes, what to check first, the fixes with their
trade-offs, and Godot's own documentation. It **verifies** a fix: once a finding resolves, the
guidance's verify clause must hold for its sustain window before the finding is marked verified. And
it builds [**a prompt for a coding agent**](prompts.md), a self-contained Markdown brief of the finding and its
evidence, with [paths and names redacted](redactor.md), and can export the **evidence bundle** beside it.
It shows all of this in **the findings view** (`GubbinsFindingsView`), a control a game places where
it likes, and previews every prompt before it is copied (`GubbinsPromptPreview`).
Stability: **experimental** (its API may change before 1.0).

Guide needs Diagnose. With the Project Setting `gubbins/modules/guide/enabled` off (or Diagnose
off, or `GUBBINS_MODULE_GUIDE=OFF` at build time) it does nothing at all: no guidance is read, no
diagnosis verifies anything, and the prompt builder and the evidence writer build and write nothing.
On, it still does nothing until asked: the guidance packs are read at the first ask.

| Question | Section |
|---|---|
| What does the guidance of a finding say? | [Guidance](#guidance) |
| How do I add guidance of my own? | [Packs of guidance](#packs-of-guidance) |
| Which guidance ships? | [The core guidance](#the-core-guidance) |
| When is a fix verified? | [Verified fixes](#verified-fixes) |
| How do I show the findings in my game? | [The findings view](#the-findings-view) |
| Where can I try it? | [The broken sample scene](#the-broken-sample-scene) |
| What does it cost the game? | [Its cost](#its-cost) |

## Guidance

A guidance is a `GubbinsGuidance`, a text `.tres` that a rule names by its id
(`GubbinsRule.guidance_id`):

| Field | What it is |
|---|---|
| `id` | A stable id, such as `guide.cpu.script`. A later guidance of the same id replaces an earlier one. |
| `title` | Its title. |
| `meaning` | What the finding means. |
| `causes` | Its likely causes, one a line. |
| `first_checks` | What to check first, in order. |
| `fixes` | The fixes, each a `GubbinsGuidanceFix`: what to do (`action`) and what it costs to do it (`trade_off`). |
| `links` | Documentation, each a `GubbinsGuidanceLink` (`title`, `url`), Godot's own documentation first. |
| `verify` | What holds once the cause is fixed: an expression of the trigger language, with an optional `for`. |

Every text is an English source string, passed through the host's `translate` when it is shown, so a
game's translation catalogue can carry it. A sentence that carries a value is one string with a named
placeholder (`{count} logical cores`), filled after translation, so a translation may move the value.

```
[gd_resource type="GubbinsGuidance" format=3]

[sub_resource type="GubbinsGuidanceFix" id="fix_1"]
action = "Bake the static lights."
trade_off = "Baking time, and baked light does not change at run time."

[sub_resource type="GubbinsGuidanceLink" id="link_1"]
title = "3D lights and shadows"
url = "https://docs.godotengine.org/en/stable/tutorials/3d/lights_and_shadows.html"

[resource]
id = &"gpu-over-budget"
title = "The GPU takes longer than its budget"
meaning = "..."
causes = PackedStringArray("...", "...")
first_checks = PackedStringArray("...", "...")
fixes = Array[GubbinsGuidanceFix]([SubResource("fix_1")])
links = Array[GubbinsGuidanceLink]([SubResource("link_1")])
verify = "gpu <= budget.gpu_ms * 0.9 for 5s"
```

## Packs of guidance

A guidance pack is a folder of guidance resources, read exactly as rule packs are: the shipped core
pack, `addons/gubbins/guidance/core/`, first, then the folders of the Project Setting
`gubbins/guidance/packs` in order; each folder's files in the order of their names (the loader's own
listing, so it works in an exported game); a later guidance of an id replaces the earlier in its
place. A pack folder that does not exist, a file in one that is not a `GubbinsGuidance`, and a
guidance with no id are reported (`GubbinsGuidebook.get_problems()`, and printed as errors).

`GubbinsGuidebook` holds them: `GubbinsGuidebook.get_shared()` is the game's (null while Guide is
off), `get_guidance(id)` finds one, `get_ids()` lists them and `reload()` reads the packs again. A test
or a tool makes its own and gives it `guidance` of its own in place of the packs.

## The core guidance

The core pack holds one guidance for each rule of Diagnose's core pack, with Godot 4.8's own advice:

| Rule | Guidance | Verify clause |
|---|---|---|
| `CPU-SCRIPT-001` | `guide.cpu.script` | `process.mean <= budget.process_ms * 0.9 for 5s` |
| `CPU-NODES-001` | `guide.cpu.nodes_processing` | `nodes_processing <= budget.nodes_processing * 0.9 for 5s` |
| `GPU-COMPILE-001` | `guide.gpu.pipeline_compiles` | `slope(compiles_draw, 1s) == 0 for 10s` |
| `CPU-DRAWCALLS-001` | `guide.cpu.draw_calls` | `draw.mean <= budget.draw_ms * 0.9 for 5s` |
| `GPU-SHADOW-001` | `guide.gpu.shadows` | `gpu <= budget.gpu_ms * 0.9 for 5s` |
| `GPU-FILL-001` | `guide.gpu.overdraw` | `gpu <= budget.gpu_ms * 0.9 for 5s` |
| `GPU-GI-001` | `guide.gpu.global_illumination` | `gpu <= budget.gpu_ms * 0.9 for 5s` |
| `PHYS-JITTER-001` | `guide.physics.jitter` | `physics_interpolation == 1 or max(frame_cap - physics_step, physics_step - frame_cap) <= 0.5 for 3s` |
| `PHYS-COST-001` | `guide.physics.cost` | `physics.mean <= budget.physics_ms * 0.9 for 5s` |
| `MEM-LEAK-001` | `guide.memory.leaks` | `slope(orphan_nodes, 5s) <= 0 and slope(resources, 5s) <= 0.1 and slope(objects, 5s) <= 2 for 30s` |
| `CPU-LOG-001` | `guide.cpu.log` | `log.per_second <= 2 for 5s` |
| `CPU-LOG-002` | `guide.cpu.idle_log` | `log.idle_hooks == 0 for 6s` |
| `MEM-GROWTH-001` | `guide.memory.growth` | `slope(static_memory, 30s) <= 2048 for 60s` |
| `MEM-PRESSURE-001` | `guide.memory.pressure` | `machine_physical_free >= budget.machine_physical_free_bytes * 2 for 10s` |
| `MEM-COMMIT-001` | `guide.memory.commit` | `machine_commit_free >= budget.machine_commit_free_bytes * 2 for 10s` |
| `MEM-VIDEO-001` | `guide.memory.video` | `counter.video_memory_used <= counter.video_memory_budget * 0.9 for 10s` |

The core pack also holds a guidance for each of the seven rewrites that the
[advisor](advisor.md) can recommend, `guide.advisor.<rewrite>`.

A time is verified at 90 % of its budget, not at the budget itself, so a fix that only just scrapes
under the line is not called verified; a leak's counts must have stopped rising for 30 seconds.

## Verified fixes

A finding is resolved when its rule's trigger has lapsed for the rule's sustain window. A fix is
verified when, after that, the guidance's verify clause has held for its own sustain window (its
`for`; without one, the rule's trigger's). The watch starts with the window after the one that
resolved the finding. Then the diagnosis marks the finding verified (`GubbinsFinding.is_verified()`,
`get_verified_usec()`) and emits `finding_verified`. If the rule is raised again first, the watch
ends and the old finding is never verified; the new finding is watched once it resolves.
`GubbinsDiagnosis.get_verifying()` lists the resolved findings still watched.

The verify clause is compiled once, with the rules, by the same compiler and over the same metrics,
and evaluated in the same pass, once a diagnose window, allocating nothing; it is evaluated at every
window, so a `slope` in it has its window full when the watch starts. A fault in a verify clause
fails at load, as a rule's does, and is reported under the guidance's id
(`gpu-over-budget: verify, column 1: unknown metric 'gpus'`), once however many rules share it; the
rule loads without a verify clause. A rule whose `guidance_id` names no guidance is reported too
(`GPU-EXAMPLE-001: guidance_id: names no guidance 'gpu-over-budget'`). A diagnosis reads the verify
clauses from the shared guidebook while Guide runs, or from its own `verify_source` (a
`GubbinsGuidebook`), and compiles them again when that guidebook reloads.

A finding also keeps the "Bound by" verdict as it was raised (`get_verdict()`), where the diagnosis
read one (its rules read a `bound_by.<cause>` figure; a test's `GubbinsScriptedMetrics.verdict`).

## The findings view

`GubbinsFindingsView` is a native `Control`: put it in a window or a scene of your own, as
you do Redline's `GubbinsPanelView` (the sample project's main scene, `project/demo/demo.tscn`,
shows the two side by side over the broken sample scene).

```gdscript
var view := GubbinsFindingsView.new()
view.diagnosis = my_diagnosis # optional: without one, the view makes its own
add_child(view)
view.prompt_copied.connect(func(finding, text, to_clipboard, previewed): print(finding.get_rule_id()))
```

Each finding is a row: its severity, its rule's title, what it costs a frame, its state where it is
resolved or verified, and **Copy prompt for an agent**. A cost of `none` means that the problem takes
no frame time, and `not measured` that nothing tells how much. The line of the state has the "Bound by"
verdict as it was raised, the rule's area, and when the finding came to its state. The detail has the
rule's id too, and each value of evidence with its name and its unit. Standing findings come first, then resolved ones, then verified ones; within each, the costliest first and a finding with
no cost last. A rule has one row: raised again, its new finding takes the row. Select a row (click
it, or reach it with the keyboard and press it) to see its guidance below the list: what it means,
the likely causes, what to check first, the fixes with their trade-offs, the evidence captured when it
was raised, the documentation (each link opens in the system's browser) and how the fix is verified. A
rule whose guidance is not installed says so. Drag the split between the list and the guidance to give
either one more room.

### Rewrite advice

While the [advisor](advisor.md) runs, a finding for which it recommends a rewrite has
a second action, **Copy rewrite prompt** (`copy_rewrite_prompt(finding)`). It takes the same way
through the preview. The selected finding shows the advice above its guidance: what is recommended
first, with its strength, hot path and expected gain; then what to do before it; then why the other
rewrites were not chosen; then what the advice rests on. While the hot paths are being measured, or
where there can be no advice, the view says so. With no advisor it shows none of this.

### The diagnosis

A game that runs a `GubbinsDiagnosis` of its own gives it to the view
(`diagnosis`); a view given none takes the shared one (`GubbinsDiagnosis.get_shared()`: the project's rule packs over
the live figures) the first time it is shown. Either way the view holds it (`acquire`) only while it is
shown, as a board holds what it shows, so a hidden view keeps no diagnosis working.

### Its controls

The view is buttons, labels and scroll containers, so it is
clickable, scrollable, reachable by keyboard and themed ([theme](theme.md)). The colours it sets
itself are the host's palette roles (`text`, `text_muted`, `accent`, `background`, and `good`,
`warning` and `bad` for states and severities; `show_background` off leaves the background to the
window); every text passes the host's `translate`.

### Its updates

It updates only on the diagnosis's signals: `finding_raised`, `finding_resolved`,
`finding_verified`, and `costs_changed`, which a diagnosis emits after an evaluation that changed a
standing finding's cost, so the order and the costs shown stay current; on `frame_state_changed`, so that the empty list
says when the frames are uneven or over their budget and no rule knows the cause (the rule `CPU-SCRIPT-001` reads the
frames; with own rules of which none reads them, the empty list cannot tell that); and on `advice_changed`,
which the rewrite source emits, for that finding's advice alone. It never processes a frame.
Its rows are a pool, made as the list first grows and reused, never freed; a row whose finding,
state, cost and wording are as shown is not written again. Hidden, out of the tree, or with Guide
off, it does nothing: it holds no diagnosis, has nothing watched for advice and listens to no signal,
and with Guide off it makes
no control at all. Shown again, it reads the diagnosis's findings once (`get_findings`,
`get_verifying`) and goes on.

## The broken sample scene

The sample project's `project/broken/coin_field.tscn` is a small level with one clear, fixable
performance fault, for trying the guidance and the prompt on a real scene: a field of coins to
collect, each spinning and bobbing where it was placed. Run it (or the demo scene, which shows it
with the panel and the findings view) and Diagnose raises the fault within a few seconds.

What the fault is **not**, so the hunt starts in the right place: it is not the coins' meshes or
materials, not draw calls or the GPU (each coin is a small mesh that casts no shadow), not physics
(there is none), not a leak (nothing is made after the level loads), and not the size of the level.
The scene itself carries no hint of the fix; the finding's guidance and its prompt are the way in.

## Its cost

What Guide costs a game is **not yet measured** for this version. Off, or on and not asked, it does
nothing; a hidden findings view does nothing either. A diagnosis with verify clauses evaluates one more compiled program a rule once a diagnose
window, in the pass it already makes, and allocates nothing for it. Building a prompt and redacting
it allocate and run on the calling thread, once a build; an evidence bundle's writing runs on a
worker thread.
