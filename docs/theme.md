# The theme of Redline and Pitwall

Every view of the suite (the findings view, the prompt preview, and the Redline panel and overlay)
has one theme, which is the suite's own. No theme, font, font size or colour of your game reaches a
view, and the theme of the suite reaches no control of your game. You choose one of three palettes:
dark (the default), light or high contrast.

![The findings view in the default theme](images/theme-findings.png)

| Question | Section |
|---|---|
| Which rules does the look follow? | [Design](#design) |
| Which fonts are there? | [Fonts](#fonts) |
| What moves, and how do I stop that? | [Motion](#motion) |
| What do the panel and the overlay take from it? | [The Redline panel and overlay](#the-redline-panel-and-overlay) |
| Which icons are there? | [Icons](#icons) |
| How do I choose light or high contrast? | [The palettes](#the-palettes) |
| My game set another theme. What now? | [Options that are gone](#options-that-are-gone) |

## Design

The rules come from current design systems and developer tools: Linear, Vercel's Geist, Radix
Colors, JetBrains' Islands theme, Material 3 and Fluent 2 motion, and WCAG 2.2 for contrast.

- **Surfaces by tone, not lines.** A frame is the palette's `background`. A row, an input or a
  card sits one step up, a hover two steps up, a pressed or selected row three. On a dark palette
  each step moves towards `text`; on a light palette a raised surface is white and a hover is a
  little darker. Lines mark only the outer edge of a frame and the edges of inputs.
- **High contrast uses edges.** On the high-contrast palette, rows and inputs take no fill and a
  1 px edge in `text`; a selected row takes a 2 px edge. Shadows are off.
- **One accent.** `accent` marks the focus ring, the caret, the text selection, the selected tab,
  the selected row's 2 px bar, the one primary button of a view, and the bar of a figure that is
  within its budget. Headers, titles and badges never take it. `good`, `warning` and `bad` mark state only.
- **Badges** are 11 px and 18 px tall, with 4 px corners: a fill of the role at 16 per cent
  (12 per cent on light) and text in the role, moved towards `text` so it reaches 4.5:1 on its
  fill. On high contrast a badge has an edge in the role and no fill.
- **Spacing** keeps to a 4 px grid: 2, 4, 8, 12, 16, 24 and 32 px. Frames have 16 px inside their
  edge (the overlay 12 px). A row has 12 px across and 8 px down; rows are 4 px apart. A section
  header has 24 px above it and 8 px below it.
- **Corners** are 4 px for badges and scroll grabbers, 6 px for buttons, inputs and tooltips,
  8 px for cards, rows, popups and dialogs, and 12 px for frames.
- **Focus** is a 2 px ring in `accent`, drawn 2 px outside the control, so the layout never
  moves. It shows when the keyboard moves the focus.
- **Scroll bars** have no track. The grabber is 6 px wide and round, 8 px while the pointer is on
  it, and shows only when the content does not fit.
- **Shadows** are only under tooltips, popups, menus and dialogs.

## Fonts

**Inter** (variable, version 4.1) sets the interface and the figures. **JetBrains Mono** (version
2.304) sets the prompt text. Both are under the SIL Open Font License 1.1, which allows shipping
them with the addon (see `THIRD-PARTY-NOTICES.md`); together they add about 440 KB.

Inter has a weight axis and an optical size axis, so one file gives every role below. Each role is
a `FontVariation` that sets its weight (`wght`) and optical size (`opsz`). Figures turn on tabular
digits (`tnum`), so a column of milliseconds lines up and a changing value does not jitter.

| Role | Size / line pitch | Weight | Theme item |
| --- | --- | --- | --- |
| View title | 15 / 20 px | 600 | `HeaderMedium` |
| Dialog title | 18 / 24 px | 600 | `HeaderLarge` |
| Time of the frame (panel, overlay) | 40 px, 28 px, tabular | 600 | `GubbinsBoard/fonts/display_font` |
| Figure of a card | 17 px, tabular | 500 | `GubbinsBoard/font_sizes/card_figure_size` |
| Cost of a finding | 16 px, tabular | 500 | `GubbinsCost` |
| Section header | 12 / 16 px, muted | 600 | `GubbinsSection`, `HeaderSmall` |
| Body, label, button | 13 / 20 px | 450 | the default font |
| Strong label, tab, row title | 13 / 20 px | 550 | `GubbinsTitle` |
| Figure | 13 / 20 px, tabular | 500 | `GubbinsNumber` |
| Unit after a figure | 13 / 20 px, muted | 450 | `GubbinsUnit` |
| Metadata | 12 / 16 px, muted, tabular | 450 | `GubbinsMeta` |
| Badge | 11 px | 550 | `GubbinsBadge*` |
| Prompt text | JetBrains Mono 12 / 20 px | 400 | `GubbinsPromptText` |

No text is smaller than 11 px or heavier than 600. The prompt text has its ligatures off (`calt`),
because it is copied as plain text and must look exactly as it pastes.

## Motion

The suite's views ease each change out: fast at the start and slow into the end. Each change has
one time and one curve, set in one table (`src/core/motion.h`). No change takes more than 250 ms.

| Change | Time | Reduced motion |
| --- | --- | --- |
| Hover in, on a row, a tab of the panel or a ghost button | 90 ms | at once |
| Hover out | 150 ms | at once |
| A row selected | 200 ms | at once |
| A badge that changes state | 200 ms | at once |
| A new finding's row opens: its height and its fade | 180 ms | an 80 ms fade only |
| The prompt preview opens, when it is embedded: fade, and growth from 97 per cent | 200 ms | a 100 ms fade only |
| The Redline panel or overlay opens: fade, and a 12 px slide from its edge | 200 ms | a 100 ms fade only |
| The panel's selected-tab line moves to the new tab | 200 ms | at once |
| The new tab's rows: fade, and a 4 px rise | 160 ms | an 80 ms fade only |
| The panel's frame grows or shrinks to the new tab | 200 ms (160 ms to shrink) | at once |
| A graph moves to a new scale | 250 ms | at once |
| A graph scrolls on, one sample a frame, between two of its draws | until its next draw | a step at each draw |

A press and a figure that changes never move. Selections that follow each other
within 150 ms (a key held down) change at once. A tween belongs to the node it changes and stops
when the change ends, so a view at rest runs nothing in a frame. A hidden view shows each change at
its end. A prompt preview in a window of its own opens as the system opens every window.

`GubbinsHost.motion` sets how the suite moves:

- **System** (the default) follows the system's setting to reduce animation. Where the system
  cannot say, the suite moves in full.
- **Full** always eases.
- **Reduced** drops movement and size changes, and keeps only short fades.

```gdscript
GubbinsHost.get_installed().motion = GubbinsHost.MOTION_REDUCED
```

## The Redline panel and overlay

The boards draw their text and graphs natively, with the fonts, sizes and spacing of the type
`GubbinsBoard` (`GubbinsPanelView` and `GubbinsOverlay` change some of them). Labels use `font`,
section headings use `heading_font` at 12 px in `text_muted`, and figures use `figure_font`. A
column of figures does not jitter, because `figure_font` has tabular digits. The panel's tab bar takes its hover fill and the inset of each title
from `TabBar/styles/tab_hovered`. It takes its separators from `HSeparator/styles/separator`.

The page answers from top to bottom. The time of the frame comes first, in large figures, with its state in
words: on time, little time left, uneven or over budget. Under it, one bar shows the frame's budget. The
parts of the work fill the bar, and the legend under it names each part and its time. Then comes the graph
of the parts, and then the other figures.

In the panel each figure has a card, with its label above it. Two cards share a line. A card takes the whole
line when its label needs it, when no card follows it, or when the panel is narrow. Such a card has its label
and its figure on one line where they fit and the figure has no bar. Sections are 16 px apart. A text that is too long
ends with an ellipsis, and its tooltip gives it whole, so no text makes the panel wider. In the overlay each
figure has one line. A table is as high as its content. Its note goes over as many lines as it needs, and in a
narrow panel the values stand under the name.

A value is in the `text` colour. It is in `warning` past the warning share of its budget, and in
`bad` past its budget. A small bar beside a figure shows its share of its budget, and the
budget stands under it (`max 16.67 ms`). When the figure is past its budget, a mark on the bar shows where
the budget ends. A dot after a label shows
that the row is pinned to the overlay.

A graph stacks its parts as soft areas. Its scale stands at the right of the plot. The line is the budget, and
a quiet band fills the room above it. A graph draws at most three grid lines, at frame times that players know:
100, 50, 33.3, 16.7, 8.3 and 4.2 ms, for 10, 20, 30, 60, 120 and 240 frames a second. Where fewer than two of
these fit, it can use round values of its axis. A small pointer at the top marks each long frame that the
suite recorded, and the tooltip of the graph says from which time on a frame is long. A graph never uses a
mean: each 4 px show the slowest frame in them, so a spike keeps its height. A frame far slower than its
neighbours is one narrow column, and no slope widens it.

A tab that is taller than the panel has a scroll bar in the space at the right of its cards. When the keyboard
moves in the panel, a ring in `accent` marks the row, and the row's tooltip shows beside it.

The panel and the overlay hide at once, because a hidden board does no work. A board that you
show again within 150 ms, or a tab that you change within 150 ms of the last change, does not
move. The panel's frame ends under its footer, and the space below the frame takes no clicks.

## Icons

The suite draws its icons from Lucide (ISC licence; see `THIRD-PARTY-NOTICES.md`) at 16 px with a
1.5 px stroke. They are in `addons/gubbins/icons/`, drawn white, and the control that shows them
tints them: muted at rest, `text` on hover. The theme lists them under the type `GubbinsIcons`
(`copy`, `close`). The close icon of an embedded window's title bar is the same `close` icon,
tinted by the theme (`Window/icons/close`).

## The palettes

| Dark | Light | High contrast |
| --- | --- | --- |
| ![Dark](images/theme-findings.png) | ![Light](images/theme-findings-light.png) | ![High contrast](images/theme-findings-high-contrast.png) |

```gdscript
GubbinsHost.get_installed().colour_scheme = GubbinsHost.SCHEME_LIGHT
```

The values are `SCHEME_DARK`, `SCHEME_LIGHT` and `SCHEME_HIGH_CONTRAST`. You can change the palette while
the game runs. Each view that is shown changes at once.

A view asks the host for the theme (`GubbinsHost.suite_theme()`) when it is shown and when the host
emits `changed`. The theme is painted once for a palette, and all views share it. Nothing is done in a
frame. In the editor a view has no theme, so a scene that you save there holds none.

If your game sets a theme on a view, the view replaces it and gives one warning. A tooltip and a menu of
a view have the theme of the suite too.

## Options that are gone

Earlier builds let a game replace the look. These options do nothing now. A script that uses one still
compiles, and gives one warning for each option.

| Gone | Use instead |
| --- | --- |
| `GubbinsHost.palette` | `GubbinsHost.colour_scheme` |
| `GubbinsHost.ui_theme`, `use_project_theme`, `get_default_ui_theme()` | nothing |
| `_colour`, `_suite_theme`, `_show_tooltip` and `_hide_tooltip` in a script that extends `GubbinsHost` | nothing |
| `GubbinsHost.show_tooltip()`, `hide_tooltip()` | nothing |

Two things do not compile or load now. Remove them from your project:

- The class `GubbinsPalette`.
- A `preload` of `default.tres`, `light.tres` or `high_contrast.tres` in `addons/gubbins/themes/`.

[How the theme is made](theme_making.md) is for a person who changes the theme in this repository.
