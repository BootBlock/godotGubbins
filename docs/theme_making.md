# How the theme of the suite is made

This page is for a person who changes the look of the suite in this repository. A game cannot replace the
theme. [The theme](theme.md) says what the look is, and how a game chooses a palette.

| Question | Section |
|---|---|
| How do colours come from the palette? | [Painting a theme from palette roles](#painting-a-theme-from-palette-roles) |
| Which styles are there? | [Type variations](#type-variations) |
| Which items must the theme have? | [Every item of every type](#every-item-of-every-type) |

## Painting a theme from palette roles

`addons/gubbins/themes/ui_default.tres` is an ordinary `Theme` (open it in the theme editor) with
one addition: its `gubbins_roles` metadata says which palette role each of its colours takes.
`GubbinsUiTheme.paint(theme, host)` copies a theme and sets each bound colour from the host, so
the file holds the shape (style boxes, fonts, sizes, constants) and the palette holds the colours.
Unpainted, the file shows the dark palette. The palettes are in `src/core/palettes.h`.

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

`GubbinsUiTheme.faults(theme)` lists any binding that names a colour or an icon the theme does not
have, or a recipe it cannot read for any kind of palette. `GubbinsUiTheme.roles(theme)` lists the
roles a theme uses, its variants' too.

## Type variations

The suite's controls take these type variations, which the theme styles.

| Variation | Base | For |
| --- | --- | --- |
| `GubbinsNumber` | `Label` | a figure, in tabular digits |
| `GubbinsCost` | `Label` | the cost of a finding, in larger tabular digits |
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
theme states stay plain.

Each of the suite's own roots draws its background with the `panel` style box of its own type,
`GubbinsFindingsView`, `GubbinsPanelView` or `GubbinsOverlay`, and keeps its content inside that
box's content margins (a board takes the left margin for all four sides).

The boards read these items of the type `GubbinsBoard` from the theme itself. `GubbinsPanelView` and `GubbinsOverlay` take the board's items unless they set
their own.

| Item | Kind | Shipped value |
| --- | --- | --- |
| `font`, `heading_font`, `figure_font`, `display_font` | font | Inter at weight 450, 600, 500 with tabular digits, and 600 with tabular digits |
| `font_size`, `heading_font_size`, `small_font_size` | font size | 13, 12 and 11 px |
| `card_figure_size`, `display_font_size` | font size | 17 and 40 px (the overlay 28 px for the second) |
| `row_pitch`, `graph_height`, `section_gap` | constant | 24, 128 and 16 px (the overlay 20, 56 and 16 px) |
| `card_gap` | constant | 8 px |
| `GubbinsPanelView/fonts/tab_font`, `GubbinsPanelView/constants/tab_height` | font, constant | Inter at weight 550; 32 px |

## Every item of every type

Godot looks for each item of a control in the theme of the view first. If the theme does not have the
item, Godot asks the themes of the game around the view, then the theme of the project, then its own
default theme, which the settings of the project change. So `ui_default.tres` has every item of every type
that a control of the suite uses, those of its menus, scroll bars and tooltips too.

`project/tests/check_own_theme.gd` proves this. It puts a loud theme round each view, and reads each item
of each control. When you add a control of a new type, the check names the items that the theme does not have.
