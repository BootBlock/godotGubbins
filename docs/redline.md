# Redline: the performance panel and overlay

Redline shows how your game performs while it runs: a panel with tabs of figures and graphs, and a
compact overlay of the figures you pin. Both are written in C++ and cost almost nothing while shown,
and nothing at all while hidden. Stability: **experimental** (its API may change before 1.0).

## Start

Add a panel, or an overlay, to a `CanvasLayer` so it draws over your game:

```gdscript
var layer := CanvasLayer.new()
add_child(layer)

var panel := GubbinsPanelView.new()
panel.position = Vector2(16, 16)
panel.size = Vector2(440, 760)
layer.add_child(panel)

var overlay := GubbinsOverlay.new()
overlay.corner = GubbinsOverlay.CORNER_TOP_RIGHT
layer.add_child(overlay)
```

Hide either one (`visible = false`) and it stops all of its work: it processes nothing, reads no
counter and takes no sample until it is shown again.

## The panel

`GubbinsPanelView` shows one tab at a time; click a tab's title, or set `current_tab`. The scroll
wheel scrolls a tab that is taller than the panel. Hover a row for what it measures. Right-click a
row to pin it to the overlay, or to unpin it.

The footer shows the panel's own cost a frame: the mean and the worst of the last 10 seconds.

The tabs come from a `GubbinsLayout` resource (`layout`). The library ships two:

| Layout | Tabs |
|---|---|
| `addons/gubbins/layouts/full.tres` (the default) | Overview, Frames, Rendering, Memory, World |
| `addons/gubbins/layouts/compact.tres` | Timing |

A layout is a list of `GubbinsLayoutTab`s, each a title and a list of figure ids. Make your own in
the inspector, or copy a shipped one. `GubbinsFigures.get_ids()` lists every id, and
`GubbinsFigures.describe(id)` says what one shows. An id is one of:

- a figure, such as `fps`, `draw_calls` or `video_memory`;
- a statistic of a part of the frame (`frame`, `work`, `physics`, `process`, `draw`), such as
  `frame.mean`, `frame.p99`, `frame.low_1` (the 1 % low) or `work.worst`;
- a graph (`graph.frame`, `graph.work`, `graph.parts`) or a heading (`heading.timing`);
- a row of your own source, `<key>/<row>` (see below).

## The overlay

`GubbinsOverlay` shows the pinned figures only, in a corner of the screen (`corner`, `margin`),
inside the safe area on devices that have one. It never takes the mouse.

Pins are a `GubbinsPins` resource (`pins`). By default the panel and the overlay share one set,
`GubbinsPins.get_shared()`, which starts from `addons/gubbins/layouts/default_pins.tres` and is saved
to `user://gubbins/pins.tres` when a pin changes, so the player's pins last between runs.

## Colours and budgets

A row's value is coloured by its band against a budget: good, warning (from `warning_share` of the
budget, 85 % by default) or bad. Budgets are a `GubbinsBudget` resource of tiers. The default,
`addons/gubbins/budgets/default.tres`, aims at 60 frames a second. Give your own to the host:

```gdscript
GubbinsHost.get_installed().budgets = load("res://my_budgets.tres")
```

Colours come from a `GubbinsPalette`. The library ships three: `addons/gubbins/themes/default.tres`,
`high_contrast.tres` and `light.tres`. Set one as the host's `palette`. A game with its own colours,
tooltips, translations or graphics tiers installs a host of its own (a `GubbinsHost` subclass) with
`GubbinsHost.install(host)`. The panel and the overlay redraw when the host's palette or budgets
change, or when it calls `notify_changed()` (for a change of its own, such as a new graphics tier).

## Your own figures

A `GubbinsSource` gives rows of your own. Register it under a key, then name its rows in a layout or
in the pins as `<key>/<row>`:

```gdscript
GubbinsFigures.register_source(&"enemies", my_source)
```

A source is sampled at its own rate, and only while a shown panel or overlay shows one of its rows.

## Switching it off

Redline is on by default. Set the project setting `gubbins/modules/redline/enabled` to `false` and
every panel and overlay does nothing, whatever the scene holds.

## Its cost

Redline times itself: the panel's footer shows its own cost a frame, and a panel or overlay
reports it to your own code (`get_self_time_mean_usec()`, `get_self_time_worst_usec()`). The
figures below were measured on 14 December 2026, on the sample project's bench scene
(`project/bench`): a camera flown round a fixed scene, uncapped.

**Its own time a frame**, from the bench's report in CI (GitHub's hosted runners, headless):

| | Windows x86_64 | Linux x86_64 |
|---|---|---|
| Panel, mean | 3.6 µs | 3.3 µs |
| Panel, worst frame | 50 µs | 39 µs |
| Overlay, mean | 1.9 µs | 1.6 µs |
| Overlay, worst frame | 26 µs | 20 µs |

Hosted runners are shared and noisy: another run of the same code read a mean of 7.1 µs and a
worst frame of 90 µs for the panel.

**What it costs the game**, from an A/B of the bench on a Windows desktop that was busy with other
work (memory 66-83 % in use, the processor near 100 %): 30 rounds of each condition, interleaved,
each run in a process of its own. Each line is the difference of the mean main-thread work a frame
from its baseline, with its 95 % confidence interval:

| Condition | Against | Difference | Redline's own time |
|---|---|---|---|
| Made, shown, then hidden | none | +0.024 ± 0.153 ms | 0 |
| The render-time probe alone | none | +0.088 ± 0.179 ms | (the engine's cost) |
| The panel, first tab | the render-time probe | +0.066 ± 0.176 ms | 0.005 ms |
| The overlay | the render-time probe | +0.004 ± 0.180 ms | 0.0039 ms |

Every difference is inside its interval: on this machine, a hidden board costs nothing that can be
measured, and a shown one costs nothing beyond the time it reports for itself. Under this load the
intervals stayed near 0.15-0.18 ms; on a quiet machine they narrow.

The render-time probe is the engine measuring the viewport's render time on the CPU and the GPU.
A panel or overlay switches it on only while it is shown with a `gpu` or `render_cpu` row (both
shipped layouts and the default pins have `gpu`), and switches it off when it is hidden. Its
cost is the engine's, so the A/B judges a board against the probe alone, not against nothing.

Text is shaped again only when a value's shown text changes: the panel wrote 24.2 texts a second
and the overlay 17.9, with the camera moving and the figures changing. Over a still scene the
overlay writes none.

A board's text is drawn as glyphs in one batch a glyph texture (the panel keeps one for its
scrolled body and one for its tab titles and footer), not as an item a row, so the engine's work
to draw a board does not grow with its rows. A changed value rewrites its own glyphs, and the batch
is sent once at the end of the frame, only when something in it changed. Every graph of a board
shares one material and is drawn in the same batch as the others. Text the batch cannot draw, in a
multichannel signed distance field or subpixel (LCD) font, or a label with a character no font
has, is drawn by Godot's text server instead.

### Measuring it yourself

Stage and import the sample project (see [building.md](building.md)), then run the A/B:

```
python tools/redline_ab.py --godot <Godot 4.8 binary> --out <folder>
```

It adds rounds until each interval is narrower than `--target-ms` (0.05 ms by default) or it has run
`--max-runs` (30). `--conditions` chooses the conditions; `--duration` and `--warm-up` set each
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
| `--redline=<condition>` | `none`, `opened-closed`, `open`, `overlay` or `render-time`, as above. |
| `--tab=<index>` | The panel's tab, for `open`. |
| `--capture=<png file>` | Saves the last frame, to look at the panel or overlay as it draws. |
| `--ui-scale=<scale>` | Sizes the board's text and spacing. |
| `--font=<system font name>`, `--msdf` | Draws the board in a system font, and as a multichannel signed distance field font. |
| `--palette=<path>` | Gives the host a `GubbinsPalette`, such as a shipped one. |

The bench exits with code 0 when it timed frames and 1 when it timed none.
