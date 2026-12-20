# The default UI theme

The suite's controls (the findings view, the prompt preview, and the text of the Redline panel and
overlay) wear a theme of their own when the game gives them none: compact, dark by default, with
tabular figures, thin borders and status badges. It is painted from the palette in force, so it
follows the default, light and high-contrast palettes, a game's own palette and a host that
overrides `_colour`, from one file.

![The findings view in the default theme](images/theme-findings.png)

## Design

The look takes its cues from developer tools people keep open beside a game for hours:

- **JetBrains' new UI** sets its interface in Inter at 13 px, with headings a step or two up and
  help text a step down. The suite uses the same scale: 13 px for text, 11 px for metadata and
  small headings, 15 px for a guidance title, 10 px for badges.
- **Tracy and Superluminal** show dense timelines where colour means something (a state, a
  thread, a cost) and the chrome stays out of the way. Here the chrome is the palette's
  `background` lifted a few per cent towards `text`, with 1 px borders at 7 to 16 per cent of
  `text`; the saturated roles (`good`, `warning`, `bad`, `accent`) are kept for data and state.
- **Chrome and Edge DevTools' performance panel** and **PIX** line their figures up: every number
  the suite shows uses Inter's tabular figures (the `tnum` feature), so a column of milliseconds
  aligns and a changing value does not jitter.
- **RenderDoc** keeps metadata beside the thing it describes, small and muted. A finding's row
  carries a metadata line: its rule, area, when it was raised, resolved and verified (as run time),
  how many values of evidence it captured, and the "Bound by" verdict.
- **Linear and Raycast** use small radii, quiet hover states and a clear focus ring. Controls have
  4 px corners (6 px for panels and windows), a hover a few per cent lighter, a pressed state in
  `accent` at 20 per cent, and a 1 px `accent` focus ring that never moves the layout.
- **Status badges**, as GitHub and Linear draw them: a tinted fill at 14 per cent of the role, a
  border at 45 per cent and the role's own colour for the text, for a finding's severity
  (critical, warning, info) and state (standing, resolved, verified).

Fonts: **Inter** (variable, version 4.1) for the interface and figures, and **JetBrains Mono**
(version 2.304) for the prompt text. Both are under the SIL Open Font License 1.1, which allows
shipping them with the addon (see `THIRD-PARTY-NOTICES.md`); together they add about 440 KB.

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

Each key names a colour as the theme's own properties name it, and each value is a recipe:

| Key | Names |
| --- | --- |
| `Button/colors/font_color` | a colour item |
| `Button/styles/hover:bg_color` | a colour of a style box (`bg_color`, `border_color`, `shadow_color`, or a line's `color`) |

| Recipe key | Means |
| --- | --- |
| `role` | the palette role (required) |
| `mix`, `amount` | a second role, and how far (0 to 1) towards it the colour goes |
| `alpha` | the colour's alpha, in place of the role's |

```gdscript
{ "Button/styles/hover:bg_color": { "role": &"background", "mix": &"text", "amount": 0.11, "alpha": 0.98 } }
```

A game can paint a theme of its own the same way, with roles of its own palette, and give the
result to the host:

```gdscript
var host := GubbinsHost.get_installed()
host.ui_theme = GubbinsUiTheme.paint(preload("res://ui/my_debug_theme.tres"), host)
```

`GubbinsUiTheme.faults(theme)` lists any binding that names a colour the theme does not have or a
recipe it cannot read; `GubbinsUiTheme.roles(theme)` lists the roles a theme uses.

## Type variations

The suite's controls take these type variations, which the shipped theme styles. A theme without
them leaves the control to its base type, so a game's theme need not know them.

| Variation | Base | For |
| --- | --- | --- |
| `GubbinsNumber` | `Label` | a figure, in tabular digits |
| `GubbinsMeta` | `Label` | a metadata line: smaller, muted, tabular digits |
| `GubbinsRow` | `PanelContainer` | one row of a list, such as a finding |
| `GubbinsBadgeBad`, `GubbinsBadgeWarning`, `GubbinsBadgeGood`, `GubbinsBadgeAccent`, `GubbinsBadgeMuted` | `Label` | a status badge in that role's colour |
| `GubbinsPromptText` | `TextEdit` | the prompt preview's text, in JetBrains Mono |

Each of the suite's own roots draws its background with the `panel` style box of its own type,
`GubbinsFindingsView`, `GubbinsPanelView` or `GubbinsOverlay`, and keeps its content inside that
box's content margins (a board takes the left margin for all four sides). A theme without the box
gives a flat background in the palette's `background` and a small fixed space.

The boards draw their text with the theme's `GubbinsBoard` font and size (tabular figures at
13 px in the shipped theme).

## The shipped palettes

| Default | Light | High contrast |
| --- | --- | --- |
| ![Default](images/theme-findings.png) | ![Light](images/theme-findings-light.png) | ![High contrast](images/theme-findings-high-contrast.png) |
