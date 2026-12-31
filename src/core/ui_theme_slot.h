#pragma once

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/theme.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_ui_theme.h"

namespace gubbins {

/// Gives one of the suite's own roots (a view, a board, a dialog) the host's `suite_theme`, always, so that no theme of
/// the game reaches it. An override that a game's code puts on a control inside is out of its reach. The theme is on that root alone, so the game's own UI is never restyled. Applied when the root
/// reads its host (shown, or the host changed) or its theme changed, never in a frame. In the editor it gives no theme,
/// so a scene saved there holds none of the suite's.
class UiThemeSlot {
public:
	/// Gives `root` (a `Control` or a `Window`) the theme that `host` has now, and warns where the game had set another.
	/// Answers whether the root's theme changed.
	template <typename Root>
	bool apply(Root &root, const GubbinsHost &host) {
		if (godot::Engine::get_singleton()->is_editor_hint()) {
			return false;
		}
		const godot::Ref<godot::Theme> worn = root.get_theme();
		const godot::Ref<godot::Theme> own = host.suite_theme();
		if (worn == own) {
			return false;
		}
		if (worn.is_valid() && !worn->has_meta(GubbinsUiTheme::SHIPPED_META)) {
			GubbinsUiTheme::warn_gone("The theme of a " + root.get_class());
		}
		root.set_theme(own);
		return true;
	}
};

} // namespace gubbins
