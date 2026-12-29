# The default UI theme

The suite's controls (the findings view, the prompt preview, and the text of the Redline panel and
overlay) wear a theme of their own when the game gives them none. It is dark by default, with
tabular figures, surfaces told apart by tone, quiet edges and status badges. It is painted from
the palette in force, so it follows the default, light and high-contrast palettes, a game's own
palette and a host that overrides `_colour`, from one file.

![The findings view in the default theme](images/theme-findings.png)

## Design

The rules come from current design systems and developer tools: Linear, Vercel's Geist, Radix
Colors, JetBrains' Islands theme, Material 3 and Fluent 2 motion, and WCAG 2.2 for contrast.

- **Surfaces by tone, not lines.** A frame is the palette's `background`. A row, an input or a
  card sits one step up, a hover two steps up, a pressed or selected row three. On a dark palette
  each step moves towards `text`; on a light palette a raised surface is white and a hover is a
  little darker. Lines mark only the outer edge of a frame and the edges of inputs.
- **High contrast uses edges.** On the high-contrast palette, rows and inputs take no fill and a
  1 px edge in `text`; a selected row takes a 2 px edge. Shadows are off.
- **Accent means interaction.** `accent` marks only the focus ring, the caret, the text
  selection, the selected tab, the selected row's 2 px bar and the one primary button of a view.
  Headers, titles and badges never take it. `good`, `warning` and `bad` mark state only.
- **Badges** are 11 px and 18 px tall, with 4 px corners: a fill of the role at 16 per cent
  (12 per cent on light) and text in the role, moved towards `text` so it reaches 4.5:1 on its
  fill. On high contrast a badge has an edge in the role and no fill.
- **Spacing** keeps to a 4 px grid: 2, 4, 8, 12, 16, 24 and 32 px. Frames have 16 px inside their
  edge (the overlay 12 px). A row has 12 px across and 8 px down; rows are 4 px apart. A section
  header has 24 px above it and 8 px below it.
- **Corners** are 4 px for badges and scroll grabbers, 6 px for buttons, inputs, rows and
  tooltips, and 8 px for frames, popups and dialogs.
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
theme without `figure_font` gives the figures `font` with tabular digits on, so a column of
figures does not jitter. The panel's tab bar takes its hover fill and the inset of each title
from `TabBar/styles/tab_hovered`. It takes its separators from `HSeparator/styles/separator`.

A value is in the `text` colour. It is in `warning` past the warning share of its budget, and in
`bad` past its budget. A colour bar before a label shows the colour of that part in the graph
below. A dot after a label shows that the row is pinned to the overlay.

A graph draws at most three grid lines, at frame times that players know: 100, 50, 33.3, 16.7, 8.3
and 4.2 ms, for 10, 20, 30, 60, 120 and 240 frames a second. Where fewer than two of these fit, it can
use round values of its axis. The labels are in the muted label font, at the right edge. The dashed line
is the budget. A graph never smooths its samples: each column of pixels shows the lowest and the
highest sample in it, so a spike stays in sight.

The panel and the overlay hide at once, because a hidden board does no work. A board that you
show again within 150 ms, or a tab that you change within 150 ms of the last change, does not
move. The panel's frame ends under its footer, and the space below the frame takes no clicks.

## Icons

The suite draws its icons from Lucide (ISC licence; see `THIRD-PARTY-NOTICES.md`) at 16 px with a
1.5 px stroke. They are in `addons/gubbins/icons/`, drawn white, and the control that shows them
tints them: muted at rest, `text` on hover. The theme lists them under the type `GubbinsIcons`
(`copy`, `close`). The close icon of an embedded window's title bar is the same `close` icon,
tinted by the theme (`Window/icons/close`).

## Which theme the suite's controls wear

Each of the suite's own controls (`GubbinsFindingsView`, `GubbinsPromptPreview`, and the boards
`GubbinsPanelView` and `GubbinsOverlay`) asks the installed host for its theme with
`GubbinsHost.suite_theme()`, which answers, first match wins:

1. what a script host's `_suite_theme()` returns, when it overrides it;
2. the host's `ui_theme`, when it has one;
3. nothing (null) when the host's `use_project_theme` is on: the control is left to the game's own
   theme, as any other control is (the themes of the nodes above it, then the project's);
4. the shipped theme (`get_default_ui_theme()`), painted from the host's colours.

The theme goes on the suite's control alone, so nothing of the game's own UI is restyled. A theme
the game set on one of the suite's controls itself is the game's choice and is never replaced. One
set on a findings view reaches its prompt preview too.

A control asks when it is shown, when its own theme changes (a theme the game clears gives way
to the host's again) and when the host emits `changed` (a game calls `notify_changed` when its
colours change; setting `palette`, `ui_theme` or `use_project_theme` emits it). An open prompt
preview follows the host too. In the editor the suite gives its controls no theme, so a scene
saved there holds none of it; a copy of the shipped theme (from an older scene, or a duplicated
control) is still known as the suite's. A game that builds a theme of its own from a copy of the
shipped one removes its `gubbins_shipped` metadata, so that the suite takes it as the game's. Nothing is done in a frame: a hidden control does nothing, and the shipped theme is
painted once a host change and shared by every control.

```gdscript
# Keep the suite in the game's own theme:
GubbinsHost.get_installed().use_project_theme = true

# Or give it a theme of the game's choosing:
GubbinsHost.get_installed().ui_theme = preload("res://ui/debug_theme.tres")

# Or the shipped theme in the light palette:
GubbinsHost.get_installed().palette = preload("res://addons/gubbins/themes/light.tres")
```

The theme is chosen through the host, beside its palette, rather than through a Project Setting,
so that the one object that already says how the suite looks says all of it, and a game can
change it at run time (a player's light or dark choice) with the same `changed` signal.

## Painting a theme from palette roles

`addons/gubbins/themes/ui_default.tres` is an ordinary `Theme` (open it in the theme editor) with
one addition: its `gubbins_roles` metadata says which palette role each of its colours takes.
`GubbinsUiTheme.paint(theme, host)` copies a theme and sets each bound colour from the host, so
the file holds the shape (style boxes, fonts, sizes, constants) and the palette holds the colours.
Unpainted, the file shows the default palette.

Each key names a colour or an icon as the theme's own properties name it, and each value is a
recipe:

| Key | Names |
| --- | --- |
| `Button/colors/font_color` | a colour item |
| `Button/styles/hover:bg_color` | a colour of a style box (`bg_color`, `border_color`, `shadow_color`, or a line's `color`) |
| `Window/icons/close` | an icon, tinted in the recipe's colour (for an icon drawn white that a control does not tint itself) |

| Recipe key | Means |
| --- | --- |
| `role` | the palette role (required) |
| `mix`, `amount` | a second role, and how far (0 to 1) towards it the colour goes |
| `lift` | how far (0 to 1) the colour goes towards white on a light palette, and towards `text` on a dark one; a raised surface is then lighter on both (not with `mix`) |
| `alpha` | the colour's alpha, in place of the role's |
| `light`, `high_contrast` | a variant: a `Dictionary` of the keys above, used on that kind of palette |

A palette is light when its `background` is lighter than a middle grey (a relative luminance above
0.18). It is high contrast when its `text` on its `background` reaches 19:1 (white on black is
21:1). A variant applies on its kind of palette, `light` first, then `high_contrast`. A variant that
names `role` replaces the colour whole; a variant that names only `alpha` changes only the alpha.
`GubbinsUiTheme.is_light(host)` and `GubbinsUiTheme.is_high_contrast(host)` say which applies.

```gdscript
# A row: one step up from the frame; white on a light palette; no fill on high contrast.
{ "GubbinsRow/styles/panel:bg_color": { "role": &"background", "lift": 0.04, "alpha": 1.0,
		"light": { "role": &"background", "lift": 1.0 }, "high_contrast": { "alpha": 0.0 } } }
```

A game can paint a theme of its own the same way, with roles of its own palette, and give the
result to the host:

```gdscript
var host := GubbinsHost.get_installed()
host.ui_theme = GubbinsUiTheme.paint(preload("res://ui/my_debug_theme.tres"), host)
```

`GubbinsUiTheme.faults(theme)` lists any binding that names a colour or an icon the theme does not
have, or a recipe it cannot read for any kind of palette. `GubbinsUiTheme.roles(theme)` lists the
roles a theme uses, its variants' too.

## Type variations

The suite's controls take these type variations, which the shipped theme styles. A theme without
them leaves the control to its base type, so a game's theme need not know them.

| Variation | Base | For |
| --- | --- | --- |
| `GubbinsNumber` | `Label` | a figure, in tabular digits |
| `GubbinsUnit` | `Label` | the unit after a figure, muted |
| `GubbinsFigure` | `HBoxContainer` | a figure and its unit, 3 px apart |
| `GubbinsMeta` | `Label` | a metadata line: smaller, muted, tabular digits |
| `GubbinsTitle` | `Label` | a title a row or a list item leads with |
| `GubbinsSection` | `Label` | a section header, with 16 px above it |
| `GubbinsCopy` | `Label` | paragraph text: a 20 px line pitch and 8 px between paragraphs |
| `GubbinsHint` | `Label` | a muted message, and a list item's bullet or number |
| `GubbinsBadgeBad`, `GubbinsBadgeWarning`, `GubbinsBadgeGood`, `GubbinsBadgeAccent`, `GubbinsBadgeMuted` | `Label` | a status badge in that role's colour |
| `GubbinsRow` | `PanelContainer` | one row of a list, such as a finding, at rest |
| `GubbinsRowHover`, `GubbinsRowSelected`, `GubbinsRowBar` | `Panel` | the layers a row eases in: its hover, its selection, and the selection's accent bar |
| `GubbinsRowContent` | `MarginContainer` | the space inside a row |
| `GubbinsList` | `VBoxContainer` | rows, or a row's lines, 4 px apart |
| `GubbinsCard` | `PanelContainer` | a group of related facts, such as the prompt preview's summary |
| `GubbinsGhostButton`, `GubbinsIconButton` | `Button` | a button with no fill at rest, with text or only an icon |
| `GubbinsGhostHighlight` | `Panel` | the hover layer a view eases in under a ghost button |
| `GubbinsPrimaryButton` | `Button` | the one primary action of a view |
| `GubbinsFindingsSplit` | `VSplitContainer` | the findings view's list and its guidance, 16 px apart |
| `GubbinsPromptText` | `TextEdit` | the prompt preview's text, in JetBrains Mono |

A view eases a row's hover and selection and a ghost button's hover with these layers, so their own
theme states stay plain. A theme the game gives may leave them out: the view then shows no hover.
Where the theme the view wears colours a type, its colour stands; where it does not, the view
colours the text by its palette role.

Each of the suite's own roots draws its background with the `panel` style box of its own type,
`GubbinsFindingsView`, `GubbinsPanelView` or `GubbinsOverlay`, and keeps its content inside that
box's content margins (a board takes the left margin for all four sides). A theme without the box
gives a flat background in the palette's `background` and a small fixed space.

The boards read these items of the type `GubbinsBoard`, and take a value of their own where the
theme has none. `GubbinsPanelView` and `GubbinsOverlay` take the board's items unless they set
their own.

| Item | Kind | Shipped value |
| --- | --- | --- |
| `font`, `heading_font`, `figure_font` | font | Inter at weight 450, 600, and 500 with tabular digits |
| `font_size`, `heading_font_size`, `small_font_size` | font size | 13, 12 and 11 px |
| `row_pitch`, `graph_height`, `section_gap` | constant | 24, 48 and 24 px (the overlay 20, 36 and 16 px) |
| `GubbinsPanelView/fonts/tab_font`, `GubbinsPanelView/constants/tab_height` | font, constant | Inter at weight 550; 32 px |

## The shipped palettes

| Default | Light | High contrast |
| --- | --- | --- |
| ![Default](images/theme-findings.png) | ![Light](images/theme-findings-light.png) | ![High contrast](images/theme-findings-high-contrast.png) |
