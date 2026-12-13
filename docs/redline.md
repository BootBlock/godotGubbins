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

<!-- MEASURED-FIGURES -->
