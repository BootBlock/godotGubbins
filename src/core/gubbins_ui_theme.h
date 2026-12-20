#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/default_palette.h"

namespace gubbins {

class GubbinsHost;

/// Paints a UI theme from the host's palette roles. A theme to paint (such as the shipped `ui_default.tres`) holds the
/// shape of the suite's controls (its style boxes, fonts, sizes and constants) and, in its `gubbins_roles` metadata,
/// which palette role each of its colours takes. `paint` copies it with every bound colour read from the host, so one
/// theme suits every palette, a game's own roles and a host that overrides `_colour`.
///
/// Each key of `gubbins_roles` names a colour of the theme as the theme's own properties name it: `Type/colors/name`
/// for a colour item (`Button/colors/font_color`), or `Type/styles/name:property` for a colour of a style box
/// (`Button/styles/hover:bg_color`). Its value is a recipe: a `Dictionary` with `role` (the palette role), and
/// optionally `mix` (a second role) with `amount` (0 to 1, how far towards `mix` the colour goes) and `alpha` (the
/// colour's alpha, replacing the role's).
class GubbinsUiTheme : public godot::Object {
	GDCLASS(GubbinsUiTheme, godot::Object)

protected:
	static void _bind_methods();

public:
	/// The theme the suite paints for a host that gives none.
	static constexpr const char *DEFAULT_PATH = "res://addons/gubbins/themes/ui_default.tres";
	/// The metadata of a theme that binds its colours to palette roles.
	static constexpr const char *ROLES_META = "gubbins_roles";
	/// The metadata that marks the shipped theme a host painted, so a copy of it (saved in a scene, or taken by
	/// `Node.duplicate`) is still known as the suite's and never taken for a theme the game chose.
	static constexpr const char *SHIPPED_META = "gubbins_shipped";

	/// The type variations the suite's controls take, which the shipped theme styles. A theme without one leaves that
	/// control to its base type (a `Label` or a `PanelContainer`), so a game's theme need not know them.
	/// A figure: tabular digits, so a column of numbers lines up and a changing value does not jitter.
	static constexpr const char *TYPE_NUMBER = "GubbinsNumber";
	/// A line of metadata: units, moments, counts and sources, smaller and muted.
	static constexpr const char *TYPE_META = "GubbinsMeta";
	/// One row of a list, such as a finding.
	static constexpr const char *TYPE_ROW = "GubbinsRow";

	/// The type variation of a status badge in `role`'s colour (`bad`, `warning`, `good`, `accent` or `text_muted`;
	/// any other role takes the muted one).
	static const char *badge_type(PaletteRole role);

	/// A copy of `source` with each colour its `gubbins_roles` binds read from `host` (null: the installed host).
	/// `source` is not changed; a binding with a fault (`faults`) is left as `source` has it.
	static godot::Ref<godot::Theme> paint(const godot::Ref<godot::Theme> &source, const godot::Ref<GubbinsHost> &host);

	/// What is wrong with `source`'s bindings, one line a binding: a key that names no colour of the theme, or a recipe
	/// with no role or a value out of range. Empty for a theme that paints cleanly.
	static godot::PackedStringArray faults(const godot::Ref<godot::Theme> &source);

	/// Every palette role `source`'s bindings name, each once, in the order first named.
	static godot::PackedStringArray roles(const godot::Ref<godot::Theme> &source);
};

} // namespace gubbins
