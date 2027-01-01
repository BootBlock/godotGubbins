#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/palettes.h"

namespace gubbins {

class GubbinsHost;

/// Paints a UI theme from the host's palette roles. A theme to paint (such as the shipped `ui_default.tres`) holds the
/// shape of the suite's controls (its style boxes, fonts, sizes and constants) and, in its `gubbins_roles` metadata,
/// which palette role each of its colours takes. `paint` copies it with every bound colour read from the host, so one
/// theme suits every palette.
///
/// Each key of `gubbins_roles` names a colour of the theme as the theme's own properties name it: `Type/colors/name`
/// for a colour item (`Button/colors/font_color`), or `Type/styles/name:property` for a colour of a style box
/// (`Button/styles/hover:bg_color`). Its value is a recipe: a `Dictionary` with `role` (the palette role), and
/// optionally `mix` (a second role) with `amount` (0 to 1, how far towards `mix` the colour goes), or `lift` (0 to 1,
/// how far towards white on a light palette and towards `text` on a dark one, so a raised surface is lighter on both),
/// and `alpha` (the colour's alpha, replacing the role's). A recipe may hold a `light` and a `high_contrast` variant
/// (each a `Dictionary` of the same keys), laid over it in that order when the palette is of that kind: a variant that
/// names `role` replaces the colour whole, one that names only `alpha` changes only the alpha. A key `Type/icons/name`
/// tints an icon drawn white (its alpha is its shape) in the recipe's colour, for the icons a control draws untinted.
class GubbinsUiTheme : public godot::Object {
	GDCLASS(GubbinsUiTheme, godot::Object)

protected:
	static void _bind_methods();

public:
	/// The suite's theme.
	static constexpr const char *PATH = "res://addons/gubbins/themes/ui_default.tres";
	/// The metadata of a theme that binds its colours to palette roles.
	static constexpr const char *ROLES_META = "gubbins_roles";
	/// The metadata that marks the theme a host painted, so a copy of it (saved in a scene, or taken by `Node.duplicate`)
	/// is known as the suite's and gives no warning.
	static constexpr const char *SHIPPED_META = "gubbins_shipped";

	/// The type variations the suite's controls take, which its theme styles.
	/// A figure: tabular digits, so a column of numbers lines up and a changing value does not jitter.
	static constexpr const char *TYPE_NUMBER = "GubbinsNumber";
	/// A line of metadata: units, moments, counts and sources, smaller and muted.
	static constexpr const char *TYPE_META = "GubbinsMeta";
	/// One row of a list, such as a finding.
	static constexpr const char *TYPE_ROW = "GubbinsRow";
	/// The layers a row eases in over its rest: the hover, the selection, and the selection's accent bar.
	static constexpr const char *TYPE_ROW_HOVER = "GubbinsRowHover";
	static constexpr const char *TYPE_ROW_SELECTED = "GubbinsRowSelected";
	static constexpr const char *TYPE_ROW_BAR = "GubbinsRowBar";
	/// The space inside a row, around its lines.
	static constexpr const char *TYPE_ROW_CONTENT = "GubbinsRowContent";
	/// A stack of rows, or of a row's lines, close together.
	static constexpr const char *TYPE_LIST = "GubbinsList";
	/// A title a row or a list item leads with.
	static constexpr const char *TYPE_TITLE = "GubbinsTitle";
	/// The unit after a figure, quieter than the figure; `TYPE_FIGURE` holds the two a thin gap apart.
	static constexpr const char *TYPE_UNIT = "GubbinsUnit";
	static constexpr const char *TYPE_FIGURE = "GubbinsFigure";
	/// The figure that a row of a list leads with at its right edge, larger than the row's text.
	static constexpr const char *TYPE_COST = "GubbinsCost";
	/// A section header of a detail, with the space above it that parts it from the section before.
	static constexpr const char *TYPE_SECTION = "GubbinsSection";
	/// Paragraph copy: a taller line pitch and a gap between paragraphs.
	static constexpr const char *TYPE_COPY = "GubbinsCopy";
	/// A group of related facts on a raised surface.
	static constexpr const char *TYPE_CARD = "GubbinsCard";
	/// A button with no fill at rest, and one that shows only an icon; the view eases their hover in with a
	/// `TYPE_GHOST_HIGHLIGHT` layer.
	static constexpr const char *TYPE_GHOST_BUTTON = "GubbinsGhostButton";
	static constexpr const char *TYPE_ICON_BUTTON = "GubbinsIconButton";
	static constexpr const char *TYPE_GHOST_HIGHLIGHT = "GubbinsGhostHighlight";
	/// The one primary action of a view.
	static constexpr const char *TYPE_PRIMARY_BUTTON = "GubbinsPrimaryButton";
	/// The theme type whose icons are the suite's own (`copy`, `close`), drawn white for the control to tint.
	static constexpr const char *TYPE_ICONS = "GubbinsIcons";

	/// The relative luminance above which a palette's `background` is light (that of a middle grey, L* 50).
	static constexpr float LIGHT_LUMINANCE = 0.18f;
	/// The contrast of `text` on `background` from which a palette is high contrast (white on black is 21:1).
	static constexpr float HIGH_CONTRAST_RATIO = 19.0f;

	/// Says once that `option`, by which a game gave the suite a look of the game's, does nothing now.
	static void warn_gone(const godot::String &option);

	/// The type variation of a status badge in `role`'s colour (`bad`, `warning`, `good`, `accent` or `text_muted`;
	/// any other role takes the muted one).
	static const char *badge_type(PaletteRole role);

	/// A copy of `source` with each colour its `gubbins_roles` binds read from `host` (null: the installed host).
	/// `source` is not changed; a binding with a fault (`faults`) is left as `source` has it.
	static godot::Ref<godot::Theme> paint(const godot::Ref<godot::Theme> &source, const godot::Ref<GubbinsHost> &host);

	/// What is wrong with `source`'s bindings, one line a binding: a key that names no colour or icon of the theme, or a
	/// recipe (as it reads for any kind of palette) with no role, a value out of range, or both a mix and a lift. Empty
	/// for a theme that paints cleanly.
	static godot::PackedStringArray faults(const godot::Ref<godot::Theme> &source);

	/// Every palette role `source`'s bindings name (their variants' too), each once, in the order first named.
	static godot::PackedStringArray roles(const godot::Ref<godot::Theme> &source);

	/// Whether `host`'s palette (null: the installed host's) is light, which picks the recipes' `light` variants and
	/// lifts towards white: its `background` is lighter than a middle grey.
	static bool is_light(const godot::Ref<GubbinsHost> &host);
	/// Whether `host`'s palette (null: the installed host's) is high contrast, which picks the recipes'
	/// `high_contrast` variants: its `text` on its `background` reaches `HIGH_CONTRAST_RATIO`.
	static bool is_high_contrast(const godot::Ref<GubbinsHost> &host);
};

} // namespace gubbins
