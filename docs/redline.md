# Redline: the performance panel and overlay

Redline shows how your game performs while it runs: a panel with tabs of figures and graphs, and a
compact overlay of the figures you pin. Both are written in C++ and do no work at all while hidden.
What they cost while shown is [not yet measured](#its-cost). Stability: **experimental** (its API may
change before 1.0).

A coding agent can use [the skill `redline`](https://github.com/BootBlock/godotGubbins/blob/main/addons/gubbins/skills/redline/SKILL.md) to find a
performance problem and to prove a gain. [The README](https://github.com/BootBlock/godotGubbins#working-with-a-coding-agent) says how to install it.

| Question | Section |
|---|---|
| How do I show it? | [Start](#start) |
| How do I choose its tabs and rows? | [The panel](#the-panel) |
| How do I show only a few figures? | [The overlay](#the-overlay) |
| How do I change the colours and the limits? | [Colours and budgets](#colours-and-budgets) |
| How do I show a figure of my game? | [Your own figures](#your-own-figures) |
| How do I read a figure in a script? | [Read the figures from a script](#read-the-figures-from-a-script) |
| How do I switch it off? | [Switching it off](#switching-it-off) |
| What does it cost the game? | [Its cost](#its-cost) |

## Start

Add a panel, or an overlay, to a `CanvasLayer` so it draws over your game:

```gdscript
var layer := CanvasLayer.new()
add_child(layer)

var panel := GubbinsPanelView.new()
panel.size.x = 440
# The window's height less a 16-pixel margin, following the window as it resizes.
panel.set_anchors_and_offsets_preset(Control.PRESET_LEFT_WIDE, Control.PRESET_MODE_KEEP_WIDTH, 16)
layer.add_child(panel)

var overlay := GubbinsOverlay.new()
overlay.corner = GubbinsOverlay.CORNER_TOP_RIGHT
layer.add_child(overlay)
```

Hide either one (`visible = false`) and it stops all of its work: it processes nothing, reads no
counter and takes no sample until it is shown again. `ui_scale` sizes the text and the spacing of
either one (1 by default).

## The panel

`GubbinsPanelView` shows one tab at a time; click a tab's title, or set `current_tab`. A tab that is
taller than the panel has a scroll bar at its right. Drag the bar, or use the scroll wheel. Hover a
row for what it measures. Right-click a row to pin it to the overlay, or to unpin it.

The keyboard reaches everything in the panel. A click on the panel gives it the focus, as a click on
each control of Godot does. Then the panel takes these keys, which are the `ui_` actions of the project:

| Key | What it does |
|---|---|
| Left, Right | Opens the tab before or after this one. |
| Up, Down | Goes to the row above or below. A ring marks the row, and its tooltip shows. The panel scrolls to it. |
| Page Up, Page Down | Scrolls the tab by its height. |
| Enter | Pins or unpins the row. On the footer, it ends what the agents watch or change. |
| Escape | Lets the focus go. |

To keep all keys for the game, set `focus_mode` of the panel to `Control.FOCUS_NONE`.

A figure that has a budget shows a bar, which is its share of the budget, and the budget under the bar
(`max 16.67 ms`). The bar takes the accent colour while the figure is well inside its budget. It is grey when
the time is only the wait for a cap. The card then shows `at the cap`, or `includes a wait` when nobody can
tell how long the wait is.

A long frame gets a red mark on a graph at once. Beside the name of the graph, `longest 60.0 ms` and `marked over 41.7 ms`
tell the longest marked frame in the graph and which frames get a mark. Of long frames in a row, the longest gets it. In a
narrow panel, the tooltip tells these times.
The mark has a column up to the time of its whole frame, or to the top of the graph. The axis follows the parts alone, so
they stay readable beside a long wait. The time above the parts is in none of them. It can be a wait for the frame cap or the
screen, or work of the engine or the system outside the parts. Point at a mark to read how long its frame was, and how much of
it is in none of the parts.
The limit follows the frames before, so a high curve without a mark was not long at that time.
`Hitches (last minute)` counts the same frames. A graph shows only the last 600 frames, so it can have fewer marks.

The footer shows the panel's own cost a frame: the mean and the worst of the last 10 seconds, and `---` until they are measured. It is
processor time, so the time that other programs take from the game's main thread is not in it. The time of a click or a
key, for example to change the tab, is not in it either, nor is the time of the graphics card. Its tooltip says so. While a
coding agent can reach the game through [Pitwall](pitwall.md), a second line there says so. While an agent
keeps [watches](pitwall.md#figures) in the game, that line says how many, its tooltip says which, and a click on it ends them.
While an agent [changes values](pitwall.md#experiment) of the game, the line says so, and a click gives the game its own values back.

The tabs come from a `GubbinsLayout` resource (`layout`). The library ships two:

| Layout | Tabs |
|---|---|
| `addons/gubbins/layouts/full.tres` (the default) | Overview, Frames, Rendering, GPU, Memory, World |
| `addons/gubbins/layouts/compact.tres` | Timing |

A layout is a list of `GubbinsLayoutTab`s, each a title and a list of figure ids. Make your own in
the inspector, or copy a shipped one. `GubbinsFigures.get_ids()` lists every id, and
`GubbinsFigures.describe(id)` says what one shows. `GubbinsFigures.write_value(id, value)` writes a value
of it with its unit. An id is one of:

- a figure, such as `fps`, `draw_calls` or `video_memory`;
- a statistic of a part of the frame (`frame`, `work`, `physics`, `process`, `draw`), such as
  `frame.mean`, `frame.p99`, `frame.low_1` (the 1 % low) or `work.worst`;
- the summary of the frame (`summary.frame`): its time, its state in words, and its parts against the budget;
- a graph (`graph.frame`, `graph.work`, `graph.parts`) or a heading (`heading.timing`);
- a figure another module adds while it runs, such as Diagnose's "Bound by" verdict (`bound_by`, the
  card under the graph of the shipped Overview; see [diagnose.md](diagnose.md)), or
  Capture's hitches in the last minute (`hitches`, on the shipped Frames tab), or Counters' machine
  and process counters (`counter.process_cpu`, under their own heading, `heading.counters`, at the
  foot of the shipped Memory tab; see [counters.md](counters.md));
- the table of the passes that take the most GPU time (`gpu_passes`, on the shipped GPU tab; see
  [gpu_passes.md](gpu_passes.md));
- a cost scope's time a frame, `scope.<name>` (see [capture.md](capture.md)), or the time of one GPU
  pass, `gpu_pass.<path>`;
- a monitor that the project added with `Performance.add_custom_monitor`, by its name;
- a row of your own source, `<key>/<row>` (see below).

While Capture runs, an open panel or overlay holds its hitch recorder (unless
`gubbins/capture/hitches` is off) and marks each hitch on its graphs, its tooltip in the panel naming
the hitch's largest part and costliest scope (see [capture.md](hitches.md#record-hitches)).

Redline needs only the core. Where the module that adds a figure is switched off or not built, a
layout or a pin that names it leaves its row out quietly (`GubbinsFigures.get_missing_module(id)`
names the module), and nothing is held for it; an id no one knows is still shown, marked, so a typo
is seen.

## The overlay

`GubbinsOverlay` shows the pinned figures only, in a corner of the screen (`corner`, `margin`),
inside the safe area on devices that have one. It never takes the mouse.

Pins are a `GubbinsPins` resource (`pins`). By default the panel and the overlay share one set,
`GubbinsPins.get_shared()`, which starts from `addons/gubbins/layouts/default_pins.tres` and is saved
to `user://gubbins/pins.tres` when a pin changes, so the player's pins last between runs.

## Colours and budgets

A row's value takes the colour `warning` from `warning_share` of its budget (85 % by default), and
`bad` past the budget. Below that share it stays in the colour of the text. The wait for the vertical sync
or for a frame cap is no cost of the game, so a game that reaches its cap is not `bad`. When some frames come
late, a time that is more than 1 % longer than the cap is judged against its budget. Budgets are a
`GubbinsBudget` resource of tiers. The default,
`addons/gubbins/budgets/default.tres`, aims at 60 frames a second. Give your own to the host:

```gdscript
GubbinsHost.get_installed().budgets = load("res://my_budgets.tres")
```

The colours are those of the suite. Choose the dark, the light or the high-contrast palette with the host's
`colour_scheme` ([the palettes](theme.md#the-palettes)). A game with its own budgets, translations or graphics tiers installs a host of its own (a `GubbinsHost` subclass) with
`GubbinsHost.install(host)`. The panel and the overlay redraw when the host's `colour_scheme` or budgets
change, or when it calls `notify_changed()` (for a change of its own, such as a new graphics tier).

## Your own figures

A `GubbinsSource` gives rows of your own. Register it under a key, then name its rows in a layout or
in the pins as `<key>/<row>`:

```gdscript
GubbinsFigures.register_source(&"enemies", my_source)
```

A source is sampled at its own rate, and only while a shown panel or overlay shows one of its rows.

## Read the figures from a script

A script reads the times of the frames without a board. `GubbinsProbes` turns the measurement on while
somebody holds it:

```gdscript
var sampler: GubbinsSampler = GubbinsProbes.get_shared().acquire_sampler()
var run := GubbinsRunStats.new()
sampler.attach_run(GubbinsSampler.PART_WORK, run)
await get_tree().create_timer(10.0).timeout
print("work: median %.2f ms, p99 %.2f ms" % [run.median(), run.percentile(0.99)])
sampler.detach_run(run)
GubbinsProbes.get_shared().release_sampler()
```

`GubbinsSampler` gives the last frame, the mean, the worst, a percentile and the low of each part over
the last 1,200 frames. A `GubbinsRunStats` keeps every frame of a run that you choose, however long. The parts are
`PART_FRAME`, `PART_PHYSICS`, `PART_PROCESS`, `PART_DRAW` and `PART_WORK`, which is physics, process and draw
together, without the wait. A headless game draws nothing, so its `PART_DRAW` is 0, and its process part ends as
the engine's turn ends.

A `GubbinsFigureReader` reads any figure that the panel can show, such as a count, the GPU's time or a cost scope:

```gdscript
var reader := GubbinsFigureReader.new()
var unknown := reader.set_ids(["frame.mean", "gpu", "scope.ai_update"])
reader.acquire()
await get_tree().create_timer(2.0).timeout
print(reader.get_value("scope.ai_update"), " ms, ", reader.get_summary("frame.mean", 2.0))
reader.release()
```

`set_ids` gives back the ids that name no figure. A value is that of the last quarter of a second, and `NAN` where it is
not measured: compare it with `is_nan`. The reader measures only between `acquire` and `release`.

## Switching it off

Redline is on by default. Set the project setting `gubbins/modules/redline/enabled` to `false` and
every panel and overlay does nothing, whatever the scene holds.

## Its cost

Redline times itself: the panel's footer shows its own cost a frame, and a panel or overlay
reports it to your own code (`get_self_time_mean_usec()`, `get_self_time_worst_usec()`).

**What Redline costs a game is not yet measured** for this version. The targets are under
0.02 ms of main-thread time a frame for the open panel (under 0.05 ms in its worst frame) and
under 0.01 ms for the overlay, all of it counted: Redline's own time and the work the engine does
to draw it. A hidden board does no work at all, which the tests check on every build.

How Redline keeps the engine's share small: Godot's canvas renderer walks every visible canvas
item and every drawing command in it on every frame, whether or not anything changed. A board
therefore draws its text as glyphs in one batch a glyph texture (the panel keeps one for its
scrolled body, one for its tab titles and one for its footer), so its text no longer adds a canvas item a
row. A changed value rewrites its own glyphs, and the batch is sent once at the end of the frame,
only when something in it changed. Each graph still has a canvas item of its own, but every graph
of a board shares one material, so the engine draws them in one batch. Text the batch cannot draw
(in a multichannel signed distance field or subpixel LCD font, with a glyph whose image has no
texture, or a label with a character no font has) is drawn by Godot's text server instead.

Text is shaped again only when a value's shown text changes; over a still scene a board writes no
text at all. The panel keeps the text that it shaped, so a tab that you open again shapes none of it. After the panel
opens, it shapes the labels of its other tabs, for about 0.05 ms in each frame until all are done. The first texts of a
table are shaped in the same way, and the table shows when they are ready.

A click on a tab costs less than in the version before this one. This was measured on 1 January 2027 on Windows, in
the release template without a window, with the shipped layout. The two versions ran in turn, three times each:

| Time of one click, the medians of each tab in each run | This version | The version before |
|---|---|---|
| Panel 440 px wide | 0.4 to 1.7 ms | 0.7 to 3.5 ms |
| Panel 280 px wide | 0.4 to 1.6 ms | 0.7 to 3.3 ms |

These are elapsed times, so the time that other programs took from the game is in them. The frames after a click also have
some work, above all when a tab with a table opens for the first time. The two versions count those frames in different
ways: this version counts processor time, and the version before counted elapsed time. Their values for those frames are
therefore not comparable.

An earlier version, which drew each piece of text in a canvas item of its own, did not meet the
targets. Its A/B ran on 14 December 2026 on a desktop busy with other work (72 to 98 % of its
memory and 83 to 100 % of its processor in use, read while it ran). Taking each round's runs as a
pair, with a sign-test interval, the game's main-thread work rose by about 0.1 to 0.36 ms a frame
with a board shown, 30 to 40 times the board's own time. That is why its drawing was rebuilt as above. Its own time was 3 to 9 µs a frame
(mean), so almost all of the cost was the engine drawing it.

### Measuring it yourself

Stage and import the sample project (see [building.md](building.md)), then run the A/B:

```
python tools/redline_ab.py --godot <Godot 4.8 binary> --out <folder>
```

It adds rounds until each interval is narrower than `--target-ms` (0.05 ms by default) or it has run
`--max-runs` (30). It judges each board by rounds: in each round every condition runs once, and the
difference within a round is what counts, so a slow round does not widen every interval. `--max-fps`
caps the frame rate, the condition `diagnosis` runs the rules without a board, `--resume` adds rounds to an earlier `--out`, and `--void-rounds` leaves out
rounds you know were disturbed. `--conditions` chooses the conditions; `--duration` and `--warm-up` set each
run's length. The summary (`summary.json` in `--out`) lists each condition's figures. Record the
machine's load with them: these figures depend on the machine and on what else it runs.

The bench scene runs on its own too:

```
godot --path project res://bench/bench.tscn -- [options]
```

| Option | What it does |
|---|---|
| `--duration=<seconds>`, `--warm-up=<seconds>` | The length of the timed run (20 s), after a warm-up (2 s). |
| `--report=<file>` | Where the JSON report goes (`user://gubbins/bench/last.json`). |
| `--redline=<condition>` | `none` (no board), `opened-closed` (a panel shown for a moment, then hidden), `open` (the panel), `overlay`, or `render-time` (no board, only the measurement of the render time that a board turns on). |
| `--tab=<index>` | The panel's tab, for `open`. |
| `--max-fps=<frames>` | Caps the frame rate (0, the default: no cap). |
| `--capture=<png file>` | Saves the last frame, to look at the panel or overlay as it draws. |
| `--ui-scale=<scale>` | Sizes the board's text and spacing. |
| `--font=<system font name>`, `--msdf` | Draws the board in a system font, and as a multichannel signed distance field font. |
| `--scheme=<name>` | The palette: `dark` (the default), `light` or `high_contrast`. |

The bench exits with code 0 when it timed frames and 1 when it timed none.

To compare two looks, take pictures of every view over one fixed set of data (Windows only):

```
python tools/look_pictures.py --godot <Godot 4.8 binary> --out <folder>
```

It draws a calm game and a game with spikes, in each palette, at 200 per cent and in a narrow width.
Each run has a picture of each tab, and two with the keyboard in the panel. No window appears on the
screen. `--only <part of a name>` takes some of the runs.
`--documents` takes the pictures of these documents again, and replaces them in `docs/images`.
`--gpu-index <n>` chooses the graphics card. The pictures need no fast card, and each run prints the name of its card.
