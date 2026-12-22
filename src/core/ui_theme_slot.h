#pragma once

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/theme.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_ui_theme.h"

namespace gubbins {

/// The theme one of the suite's own roots (a view, a board, a dialog) wears: the host's `suite_theme`, set on that root
/// alone, so the game's own UI is never restyled. A theme the game set on the root itself is the game's choice and is
/// never replaced. Applied when the root reads its host (shown, or the host changed) or its theme changed, never in a
/// frame. In the editor it gives no theme, so a scene saved there holds none of the suite's.
class UiThemeSlot {
public:
	/// Gives `root` (a `Control` or a `Window`) the theme `host` names now, unless the game set one of its own on it.
	/// Answers whether the root's theme changed.
	template <typename Root>
	bool apply(Root &root, const GubbinsHost &host) {
		if (godot::Engine::get_singleton()->is_editor_hint() || overridden(root, host)) {
			return false;
		}
		const godot::Ref<godot::Theme> current = root.get_theme();
		applied_ = host.suite_theme();
		if (applied_ == current) {
			return false;
		}
		root.set_theme(applied_);
		return true;
	}

	/// Whether `root` wears a theme the game set on it: not the one this slot gave it, not the one `host` gives the
	/// suite now, and no copy of a shipped theme a host painted.
	template <typename Root>
	bool overridden(const Root &root, const GubbinsHost &host) const {
		const godot::Ref<godot::Theme> current = root.get_theme();
		return current.is_valid() && current != applied_ && !current->has_meta(GubbinsUiTheme::SHIPPED_META) &&
				current != host.suite_theme();
	}

	/// Takes back the theme this slot gave `root`, so `root` inherits its parent's. A theme the game set stays.
	template <typename Root>
	void withdraw(Root &root) {
		const bool worn = applied_.is_valid() && root.get_theme() == applied_;
		applied_.unref();
		if (worn) {
			root.set_theme(applied_);
		}
	}

private:
	/// The theme this slot last set, so it tells it from one the game set.
	godot::Ref<godot::Theme> applied_;
};

} // namespace gubbins
